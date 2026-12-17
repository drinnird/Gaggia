#pragma once
// POSIX/VFS adapter shared by host tests and ESP32 LittleFS candidate.
// Paths are fixed trusted constants. No user filenames, formatting or erase.
#include "ProfileJournal.h"
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <cerrno>
namespace gaggia::target {
class ProfileSlotIo {
public:
    ProfileSlotIo(const char* a,const char* b):paths_{a,b}{}
    SlotRead read(int slot,uint8_t* out,size_t cap,size_t& n)const{
        n=0;int fd=openPath(slot,O_RDONLY);if(fd<0)return errno==ENOENT?SlotRead::Missing:SlotRead::IoError;
        struct stat st{};SlotRead result=SlotRead::IoError;
        if(fstat(fd,&st)==0){
            if(!S_ISREG(st.st_mode)||st.st_size<0||uint64_t(st.st_size)>cap)result=SlotRead::Invalid;
            else{n=static_cast<size_t>(st.st_size);uint8_t extra=0;
                if(readAll(fd,out,n)&&readSome(fd,&extra,1)==0)result=SlotRead::Ok;
            }
        }
        if(::close(fd)!=0)result=SlotRead::IoError;
        return result;
    }
    SlotMatch matches(int slot,const uint8_t* expected,size_t n)const{
        int fd=openPath(slot,O_RDONLY);if(fd<0)return SlotMatch::IoError;
        uint8_t chunk[128];SlotMatch result=SlotMatch::Equal;
        size_t pos=0;while(pos<n){const size_t want=std::min(n-pos,sizeof chunk);auto got=readSome(fd,chunk,want);
            if(got<0){result=SlotMatch::IoError;break;}
            if(!got||std::memcmp(chunk,expected+pos,static_cast<size_t>(got))){result=SlotMatch::Different;break;}
            pos+=static_cast<size_t>(got);
        }
        if(result==SlotMatch::Equal){auto got=readSome(fd,chunk,1);if(got!=0)result=got<0?SlotMatch::IoError:SlotMatch::Different;}
        if(::close(fd)!=0)result=SlotMatch::IoError;
        return result;
    }
    bool write(int slot,const uint8_t* data,size_t n)const{
        int fd=openPath(slot,O_WRONLY|O_CREAT|O_TRUNC);if(fd<0)return false;
        size_t pos=0;while(pos<n){auto wrote=::write(fd,data+pos,n-pos);if(wrote<0&&errno==EINTR)continue;if(wrote<=0)break;pos+=static_cast<size_t>(wrote);}
        // A missing fsync implementation is an I/O failure, never claimed durable.
        bool ok=pos==n&&::fsync(fd)==0;
        if(::close(fd)!=0)ok=false;
        return ok;
    }
private:
    int openPath(int slot,int flags)const{if(slot<0||slot>1){errno=EINVAL;return -1;}return ::open(paths_[slot],flags,0600);}
    static ssize_t readSome(int fd,uint8_t* out,size_t n){ssize_t r;do{r=::read(fd,out,n);}while(r<0&&errno==EINTR);return r;}
    static bool readAll(int fd,uint8_t* out,size_t n){size_t pos=0;while(pos<n){auto r=readSome(fd,out+pos,n-pos);if(r<=0)return false;pos+=static_cast<size_t>(r);}return true;}
    const char* paths_[2];
};
}
