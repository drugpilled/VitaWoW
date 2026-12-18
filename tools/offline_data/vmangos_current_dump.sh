#!/bin/bash
# Today's vMaNGOS world database as one SQL dump (what export_world_sql.py reads): the last full dump vMaNGOS publishes
# (brotalnia/database, world_full_14_june_2021) with every world migration since applied in order (vmangos/core
# sql/migrations), in a throwaway MariaDB.
#
#   tools/offline_data/vmangos_current_dump.sh world_full_14_june_2021.sql /path/to/vmangos-core out.sql
#
# A migration that stops on a duplicate key (31 of the 1148 to November 2026 - rows the full dump already had) is run
# again statement by statement (mysql --force), so the rest of it still applies.
set -e
FULL=$1; CORE=$2; OUT=$3
[ -f "$FULL" ] && [ -d "$CORE/sql/migrations" ] && [ -n "$OUT" ] || { echo "usage: $0 world_full.sql vmangos-core out.sql"; exit 1; }
mkdir -p /run/mysqld && chown mysql:mysql /run/mysqld 2>/dev/null || true
pgrep -x mariadbd >/dev/null || { mariadbd --user=mysql --skip-grant-tables --max_allowed_packet=1G --innodb_buffer_pool_size=2G \
    --innodb_flush_log_at_trx_commit=0 >/tmp/mariadbd.log 2>&1 & sleep 5; }
mysql -e "DROP DATABASE IF EXISTS mangos; CREATE DATABASE mangos;"
mysql --max_allowed_packet=1G mangos < "$FULL"
: > /tmp/migrations.err
for f in $(ls "$CORE"/sql/migrations/*_world.sql | sort); do
    id=$(basename "$f" _world.sql)
    [ "$id" \> "20210614183000" ] || continue   # (the full dump has those)
    if ! mysql --max_allowed_packet=1G mangos < "$f" 2>>/tmp/migrations.err; then
        awk '/Add your query below/{p=1;next} /End of migration/{p=0} p' "$f" > /tmp/migration_body.sql
        mysql --force --max_allowed_packet=1G mangos < /tmp/migration_body.sql 2>>/tmp/migrations.err || true
    fi
done
# (--skip-tz-utc: game_event's start / end times are TIMESTAMP columns holding the server's wall clock - "2020-12-16
# 23:00" for Winter Veil. A plain mysqldump converts them to UTC from this machine's time zone and the holidays moved by
# its offset; this keeps the values as the full dump wrote them.)
mysqldump --complete-insert --skip-comments --skip-tz-utc --max_allowed_packet=1G mangos > "$OUT"
echo "wrote $OUT"
