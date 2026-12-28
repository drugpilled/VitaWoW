// Validate the actual converter's payloads with the same routines used by
// the streaming worker: collision tiles, and the model / water / texture
// blob headers beside them. The CI pack contains synthetic data.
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
    unsigned n[7]{},bad=0;
    for(const auto& e:index) {
        int kind=e.type==W3D_ENTRY_TERRAIN?0:e.type==W3D_ENTRY_GROUND?1:e.type==W3D_ENTRY_COLLISION?2:
                 e.type==W3D_ENTRY_LIQUID?3:e.type==W3D_ENTRY_MODEL?4:e.type==W3D_ENTRY_WATER?5:
                 e.type==W3D_ENTRY_TEXTURE?6:-1;
        if(kind<0)continue;
        std::vector<uint8_t> bytes(e.size);
        if(!w3dSeek64(f,e.offset) || std::fread(bytes.data(),1,e.size,f)!=e.size){++bad;continue;}
        using namespace w3d_integrity;
        Error error=kind==0?terrain(bytes.data(),bytes.size(),e.id):
                    kind==1?ground(bytes.data(),bytes.size(),e.id):kind==2?collision(bytes.data(),bytes.size(),e.id):
                    kind==3?liquid(bytes.data(),bytes.size(),e.id):kind==4?model(bytes.data(),bytes.size()):
                    kind==5?water(bytes.data(),bytes.size(),e.id):texture(bytes.data(),bytes.size());
        ++n[kind];
        if(error!=Error::None){++bad;std::printf("FAIL kind %d id %u error %u\n",kind,e.id,unsigned(error));}
    }
    std::fclose(f);
    if(!n[0]||!n[2]||(!noGround&&!n[1])||(noGround&&n[1]))++bad;
    std::printf("Converter payloads: TERR %u GRND %u COLL %u LIQD %u MODL %u WATR %u TEX %u failures %u\n",
                n[0],n[1],n[2],n[3],n[4],n[5],n[6],bad);
    return bad!=0;
}
