#pragma once
// A flash file system that lasts as long as the test, and can lose power in the middle of a write.
#include "Stream.h"
#include <map>
#include <memory>
#include <string>
#include <vector>
#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"
namespace fs{
struct Disk{std::map<std::string,std::vector<uint8_t>> files;bool dead=false;long budget=-1;unsigned writes=0;}; // budget: bytes until the power goes
class File:public Stream{
 Disk* d=nullptr;std::string path_;size_t at=0;bool w=false,ok=false;
public:
 File(){}File(Disk* disk,const std::string& n,bool writing,bool open):d(disk),path_(n),w(writing),ok(open){}
 explicit operator bool()const{return ok;}
 using Stream::read;using Print::write;
 int read()override{uint8_t c;return read(&c,1)==1?c:-1;}
 size_t read(uint8_t* b,size_t n){if(!ok||!d->files.count(path_))return 0;auto& v=d->files[path_];size_t k=at<v.size()?v.size()-at:0;if(k>n)k=n;for(size_t i=0;i<k;++i)b[i]=v[at+i];at+=k;return k;}
 int available()override{return ok&&d->files.count(path_)?int(d->files[path_].size()-at):0;}
 int peek()override{return available()?d->files[path_][at]:-1;}
 size_t write(const uint8_t* b,size_t n)override{if(!ok||!w||d->dead)return 0;++d->writes;if(d->budget>=0){if(long(n)>d->budget){n=size_t(d->budget);d->dead=true;}d->budget-=long(n);}auto& v=d->files[path_];v.insert(v.end(),b,b+n);return n;}
 size_t size()const{const auto i=d->files.find(path_);return ok&&i!=d->files.end()?i->second.size():0;}
 bool seek(uint32_t p){at=p;return true;}size_t position()const{return at;}
 void close(){ok=false;}const char* path()const{return path_.c_str();}const char* name()const{return path_.c_str();}bool isDirectory()const{return false;}File openNextFile(){return File();}
};
class FS{public:Disk disk;
 File open(const char* p,const char* m="r",bool=false){const bool have=disk.files.count(p);if(m[0]=='r')return File(&disk,p,false,have);if(disk.dead)return File();if(m[0]=='w'){disk.files[p].clear();}else disk.files[p];return File(&disk,p,true,true);}
 File open(const std::string& p,const char* m="r",bool c=false){return open(p.c_str(),m,c);}
 bool exists(const char* p){return disk.files.count(p);}bool remove(const char* p){return !disk.dead&&disk.files.erase(p);}bool mkdir(const char*){return true;}bool rmdir(const char*){return true;}
 bool rename(const char* a,const char* b){if(disk.dead||!disk.files.count(a))return false;disk.files[b]=disk.files[a];disk.files.erase(a);return true;}
 size_t totalBytes(){return 4063232;}size_t usedBytes(){size_t n=0;for(auto& f:disk.files)n+=f.second.size();return n;}
};
}
using fs::File;
