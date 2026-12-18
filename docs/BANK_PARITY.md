# Bank parity (single player vs vMaNGOS 1.12)

Audited 2026-12-18 against vMaNGOS `ItemHandler.cpp` (bank opcodes), `Player::CanBankItem`, `CanStoreItem`, `SplitItem`,
`CanUseBank`, `SendPreparedGossip` and `Conditions.cpp`. Tests: `ONLY_BANK=1` (net/tests/offline_bank_test.hpp) and the
bank part of `ONLY_BANKAH=1`.

| Area | Before | Now |
| --- | --- | --- |
| Deposit / withdraw (CMSG_AUTOBANK_ITEM, CMSG_AUTOSTORE_BANK_ITEM) | always a new empty slot; BANK_FULL even when a stack had room | units join stacks with room first (main slots, special bags, other bags), the rest takes one free slot; nothing moves if it does not all fit |
| Free bank slot order | main slots, then any bag | a bag made for the item (herb, soul, enchanting, quiver, ammo pouch) first, then the 24 slots, then the other bags |
| CanUseBank | bank moves worked from anywhere | every bank position needs the banker opened, alive and within 15 yd: else TOO_FAR_AWAY_FROM_BANK (35) |
| Split in the bank (CMSG_SPLIT_ITEM) | bags only | any two slots of bags and bank; onto a same-item stack with room; whole stack 27, more than the stack 26 |
| Destroy in the bank (CMSG_DESTROYITEM) | ignored | items in the bank and empty bank bags |
| Bank bag out of its slot | impossible (server and UI) | AUTOSTORE_BANK_ITEM from slot 63-68 (empty only: CAN_ONLY_DO_WITH_EMPTY_BAGS 31); UI: pick the bag, "Bag to bags" |
| Unbought bank bag slot | ITEM_DOESNT_GO_TO_SLOT (3) | MUST_PURCHASE_THAT_BAG_SLOT (34) |
| Bags in bag slots (bank and worn) | came back out unbound | a bind-on-equip bag is soulbound once slotted (`_StoreItem`: BIND_WHEN_EQUIPPED && IsBagPos) |
| Bankers | a banker who ends a quest (Karus 3309, Idriana 4155) showed only the quest: bank unreachable; database menus dropped GOSSIP_OPTION_BANKER | bank option (9) kept in database menus; built-in quest menu adds "I would like to check my deposit box." |
| CONDITION_ITEM_WITH_BANK (23) | did not count the bank | counts it (CONDITION_ITEM 2 still does not) |

Already at parity (checked, unchanged): 24 slots + 6 bag slots, slot prices from BankBagSlotPrices.dbc (safelocs.txt `K`
lines) with FAILED_TOO_MANY / INSUFFICIENT_FUNDS, bags inside bank bags (family rules), soulbound and crafted provenance
moving with items, quest item counts ignoring the bank, save of bank items, bank bags and slots bought.

Not done, as in-house touch UI choices: dragging between the bank and the paper doll or bag slots, and split / destroy
buttons inside the bank window (the server accepts those packets). Unique items (item_template MaxCount, counted with
the bank) are not modelled anywhere yet; that is an item-system gap, not a bank one.
