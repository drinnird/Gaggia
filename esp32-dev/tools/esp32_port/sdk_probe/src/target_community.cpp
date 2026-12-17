// Compile-only community-profile inspection. No library insertion, selection,
// storage, network, task or actuator call. Caller owns immutable source/index.
#include "../../target/Gen3ProfilePreview.h"
extern "C" __attribute__((noinline)) unsigned gaggia_gen3_preview_link_check(const char* bytes,size_t length,const gaggia::target::Gen3ScreenPolicy& policy,gaggia::target::Gen3Preview& out,bool screen){
    using namespace gaggia::target;
    return screen?unsigned(Gen3ProfilePreview::screen(bytes,length,policy,out)):unsigned(Gen3ProfilePreview::parse(bytes,length,out));
}
