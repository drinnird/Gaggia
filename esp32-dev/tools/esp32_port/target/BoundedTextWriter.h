#pragma once
// Service-only JSON/text responses; always reserve NUL, clear on failure.
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string_view>
namespace gaggia::target {
struct BoundedTextWriter {
        char* out;size_t cap,pos=0;bool ok=true;
        void fail(){ok=false;if(out&&cap)out[0]=0;}
        // Literal/data append never interprets its input as a printf format.
        void append(std::string_view text){
            if(!ok)return;
            if(!out||pos>=cap){fail();return;}
            if(text.size()>=cap-pos){fail();return;}
            if(!text.empty())std::memcpy(out+pos,text.data(),text.size());
            pos+=text.size();out[pos]=0;
        }
        // Compiler checks the format and argument types at every call site.
        void format(const char* fmt,...) __attribute__((format(printf,2,3))){
            if(!ok)return;
            if(!out||pos>=cap){fail();return;}
            va_list args;va_start(args,fmt);
            const int n=std::vsnprintf(out+pos,cap-pos,fmt,args);
            va_end(args);
            if(n<0||size_t(n)>=cap-pos){fail();return;}
            pos+=size_t(n);
        }
    };
}
