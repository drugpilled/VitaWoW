// Validate the actual converter's static collision payloads with the same
// routines used by the streaming worker. The CI pack contains synthetic data.
#include "../../common/w3d_collision_integrity.h"
#include "../../common/w3d_pack_reader.hpp"
#include <cstdio>
#include <cstring>

int main(int argc,char** argv) {
    if(argc!=2 && argc!=3)return 2;
    const bool noGround=argc==3 && std::strcmp(argv[2],"--no-ground")==0;
    std::vector<W3dEntry> index;
    W3dPackInfo info{};
    char err[128]{};
    if(!readPackIndex(argv[1],index,&info,err,sizeof err)){std::fprintf(stderr,"%s\n",err);return 2;}
    FILE* f=std::fopen(argv[1],"rb");
    if(!f)return 2;
    unsigned n[4]{},bad=0;
    for(const auto& e:index) {
        int kind=e.type==W3D_ENTRY_TERRAIN?0:e.type==W3D_ENTRY_GROUND?1:e.type==W3D_ENTRY_COLLISION?2:e.type==W3D_ENTRY_LIQUID?3:-1;
        if(kind<0)continue;
        std::vector<uint8_t> bytes(e.size);
        if(std::fseek(f,e.offset,SEEK_SET)!=0 || std::fread(bytes.data(),1,e.size,f)!=e.size){++bad;continue;}
        using namespace w3d_integrity;
        Error error=kind==0?terrain(bytes.data(),bytes.size(),e.id):
                    kind==1?ground(bytes.data(),bytes.size(),e.id):kind==2?collision(bytes.data(),bytes.size(),e.id):
                    liquid(bytes.data(),bytes.size(),e.id);
        ++n[kind];
        if(error!=Error::None){++bad;std::printf("FAIL kind %d tile %u error %u\n",kind,e.id,unsigned(error));}
    }
    std::fclose(f);
    if(!n[0]||!n[2]||(!noGround&&!n[1])||(noGround&&n[1]))++bad;
    std::printf("Converter collision payloads: TERR %u GRND %u COLL %u LIQD %u failures %u\n",n[0],n[1],n[2],n[3],bad);
    return bad!=0;
}
