#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winioctl.h>
#include <algorithm>
#include <memory>
#include <vector>
#include <set>
#include <string>
#include <cstdio>
#include <clocale>
using namespace std;
using I=long long;
using S=wstring;
using P=void*;
constexpr I MB=1048576, block=8*MB;
void check(bool ok,S msg=L"Windows file operation failed"){
 if(!ok) throw msg+L" (Windows "+to_wstring(GetLastError())+L")";
}
S sizeText(I n){if(n<1024)return to_wstring(n)+L" bytes";if(n<MB)return to_wstring((n+1023)/1024)+L" KiB";wchar_t t[64];swprintf(t,64,L"%.2f %ls",double(n)/(n>=1024*MB?1024*MB:MB),n>=1024*MB?L"GiB":L"MiB");return t;}
struct File{
 HANDLE h=INVALID_HANDLE_VALUE;
 void close(){if(h!=INVALID_HANDLE_VALUE){CloseHandle(h);h=INVALID_HANDLE_VALUE;}}
 ~File(){close();}
 void flush(){if(h!=INVALID_HANDLE_VALUE)check(FlushFileBuffers(h),L"Cannot flush output");}
};
using Reader=I(*)(P,P,const void**);
using Seek=I(*)(P,P,I,int);
struct Api{
 HMODULE dll=LoadLibraryExW(L"archiveint.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
 template<class T>T load(const char*n){auto p=GetProcAddress(dll,n);if(!p)throw S(L"Missing Windows archive reader function: ")+S(n,n+strlen(n))+L" "+to_wstring(GetLastError());return reinterpret_cast<T>(p);}
#define FN(r,n,...) r (*n)(__VA_ARGS__)=load<decltype(n)>("archive_" #n)
 FN(P,read_new); FN(int,read_free,P); FN(int,read_set_seek_callback,P,Seek);
 FN(int,read_open,P,P,P,Reader,P); FN(int,read_next_header,P,P*); FN(I,read_data,P,P,size_t);
 FN(const char*,error_string,P); FN(const wchar_t*,entry_pathname_w,P);
 FN(int,entry_is_encrypted,P); FN(int,entry_hardlink_is_set,P); FN(P,entry_symlink_w,P);
 FN(int,entry_filetype,P);
#undef FN
 ~Api(){FreeLibrary(dll);}
};
struct Entry{S name;I size;bool dir;};
S safeName(const wchar_t*p,bool dir){
 if(!p)throw S(L"Unreadable filename.");
 S s=p;replace(s.begin(),s.end(),L'/',L'\\');
 while(s.starts_with(L".\\"))s.erase(0,2);
 if(dir&&s.ends_with(L"\\"))s.pop_back();
 if(dir&&(s==L"."||s.empty()))return {};
 for(size_t i=0;i<=s.size();){
 auto j=s.find(L'\\',i);S part=s.substr(i,j-i),base=part.substr(0,part.find(L'.'));
 CharUpperBuffW(base.data(),base.size());
 if(part.empty()||part.back()==L'.'||part.back()==L' '||part.find_first_of(L":*?\"<>|")!=S::npos||
 base==L"CON"||base==L"NUL"||base==L"AUX"||base==L"PRN"||base.starts_with(L"COM")&&base.size()==4||base.starts_with(L"LPT")&&base.size()==4)
 throw S(L"Unsupported or unsafe path: ")+s;
 if(j==S::npos)break;
 i=j+1;
 }return s;
}
struct Job{
 Api api;File src,out;S path,folder;
 I length=0,pos=0,allocated=0,total=0,need=0,freed=0,done=0;
 vector<Entry> entries;
 vector<I> trace,at,last;
 vector<char> buf=vector<char>(MB),data=vector<char>(MB);
 size_t step=0;
 bool writing=false,consume=false,changed=false,eligible=false;
 S error;
 void (*progress)(int,S)=nullptr;
 Job(S p):path(p),folder(p+L".extracted"){
 src.h=CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 check(src.h!=INVALID_HANDLE_VALUE,L"Cannot open archive");
 BY_HANDLE_FILE_INFORMATION f{};check(GetFileInformationByHandle(src.h,&f));
 if(f.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY))throw S(L"Choose a local regular archive.");
 LARGE_INTEGER l;check(GetFileSizeEx(src.h,&l));length=l.QuadPart;
 if(length<=0||length>8LL*1024*1024*MB)throw S(L"Invalid archive size.");
 last.resize((length+block-1)/block,-1);
 wchar_t root[MAX_PATH],fs[64];
 eligible=f.nNumberOfLinks==1&&!(f.dwFileAttributes&(FILE_ATTRIBUTE_SPARSE_FILE|FILE_ATTRIBUTE_COMPRESSED|FILE_ATTRIBUTE_ENCRYPTED|FILE_ATTRIBUTE_READONLY))&&
 GetVolumePathNameW(p.c_str(),root,MAX_PATH)&&GetDriveTypeW(root)==DRIVE_FIXED&&GetVolumeInformationW(root,nullptr,0,nullptr,nullptr,nullptr,fs,64)&&S(fs)==L"NTFS";
 }
 I available(){ULARGE_INTEGER space;check(GetDiskFreeSpaceExW(path.substr(0,path.rfind(L'\\')+1).c_str(),&space,nullptr,nullptr));return space.QuadPart;}
 static I seek(P,P ctx,I off,int origin){
 auto& j=*(Job*)ctx;I base=origin==0?0:origin==1?j.pos:j.length;
 if(off< -base||off>j.length-base)return -1;
 return j.pos=base+off;
 }
 void release(){
 if(!step)return;
 I b=trace[step-1]/block;
 if(last[b]!=I(step-1)||(b+1)*block>length)return;
 out.flush();
 FILE_ZERO_DATA_INFORMATION z{};z.FileOffset.QuadPart=b*block;z.BeyondFinalZero.QuadPart=(b+1)*block;
 DWORD n;check(DeviceIoControl(src.h,FSCTL_SET_ZERO_DATA,&z,sizeof z,nullptr,0,&n,nullptr),L"Cannot reclaim archive space");
 changed=true;freed+=block;
 }
 static I read(P,P ctx,const void** ptr){
 Job& j=*(Job*)ctx;
 try{
 if(j.pos==j.length)return 0;
 if(j.writing){
 if(j.step>=j.trace.size()||j.trace[j.step]!=j.pos)throw S(L"Archive read order changed.");
 if(j.consume)j.release();
 }else{
 j.last[j.pos/block]=j.trace.size();j.trace.push_back(j.pos);j.at.push_back(j.allocated);
 }
 LARGE_INTEGER x;x.QuadPart=j.pos;check(SetFilePointerEx(j.src.h,x,nullptr,FILE_BEGIN));
 DWORD got=0,n=DWORD(min({MB,j.length-j.pos,block-j.pos%block}));
 check(ReadFile(j.src.h,j.buf.data(),n,&got,nullptr)&&got==n,L"Archive read failed");
 *ptr=j.buf.data();j.pos+=got;j.step++;return got;
 }catch(const S&e){j.error=e;return -1;}catch(...){j.error=L"Insufficient memory.";return -1;}
 }
 void pass(){
 step=0;pos=allocated=done=0;
 P a=api.read_new();if(!a)throw S(L"Cannot start archive reader.");
 unique_ptr<void,decltype(api.read_free)> guard(a,api.read_free);
 auto status=[&](I rc){if(!error.empty())throw error;if(rc<0){auto m=api.error_string(a);S s=L"Unsupported or damaged archive";if(m){s+=L": ";while(*m)s+=wchar_t(*m++);}throw s;}};
 for(auto n:{"format_rar","format_rar5","format_zip","format_7zip","format_tar","filter_gzip","filter_bzip2","filter_xz","filter_zstd"}){
 auto fn=api.load<int(*)(P)>(("archive_read_support_"+string(n)).c_str());fn(a);
 }
 status(api.read_set_seek_callback(a,seek));status(api.read_open(a,this,nullptr,read,nullptr));
 P e;size_t k=0;set<S> files,dirs;ULONGLONG tick=0;
 for(;;){
 int rc=api.read_next_header(a,&e);status(rc);if(rc==1)break;
 int type=api.entry_filetype(e)&0170000;bool dir=type==0040000;
 if((!dir&&type!=0100000)||api.entry_is_encrypted(e)||api.entry_hardlink_is_set(e)||api.entry_symlink_w(e))throw S(L"Encrypted entries, links and special files are unsupported.");
 S name=safeName(api.entry_pathname_w(e),dir);if(name.empty())continue;
 S dest=folder+L"\\"+name;
 if(dest.size()>=247)throw S(L"Output path too long. Move the archive closer to the drive root.");
 if(writing&&(k>=entries.size()||entries[k].name!=name||entries[k].dir!=dir))throw S(L"Archive entries changed.");
 for(size_t i=0;;){
 auto next=name.find(L'\\',i);bool final=next==S::npos;
 S sub=name.substr(0,next),key=sub;CharUpperBuffW(key.data(),key.size());
 if(files.count(key))throw S(L"Duplicate or conflicting filename: ")+sub;
 S target=folder+L"\\"+sub;
 if(final&&!dir){
 if(dirs.count(key))throw S(L"Path conflict.");
 files.insert(key);
 if(writing){out.h=CreateFileW(target.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);check(out.h!=INVALID_HANDLE_VALUE,L"Cannot create "+target);}
 }else if(dirs.insert(key).second&&writing)check(CreateDirectoryW(target.c_str(),nullptr),L"Cannot create "+target);
 if(final)break;
 i=next+1;
 }
 I count=0;
 for(;;){
 I n=api.read_data(a,data.data(),data.size());status(n);if(!n)break;
 if(dir)throw S(L"Unexpected directory content.");
 if(writing){DWORD w;check(WriteFile(out.h,data.data(),DWORD(n),&w,nullptr)&&w==n,L"Output write failed");}
 count+=n;done+=n;allocated+=((n+4095)/4096)*4096;
 if(progress&&GetTickCount64()-tick>120){tick=GetTickCount64();progress(int(min<I>(99,writing?100*done/max<I>(1,total):100*I(step)*MB/length)),name);}
 }
 if(writing){if(count!=entries[k].size)throw S(L"Output size mismatch.");if(consume)out.flush();out.close();}
 else entries.push_back({name,count,dir});
 k++;
 }
 if(!k||writing&&(k!=entries.size()||step!=trace.size()))throw S(L"Empty archive or inconsistent read sequence.");
 if(!writing){
 total=done;I reclaimed=0;
 for(size_t i=0;i<trace.size();i++){
 need=max(need,at[i]-reclaimed);
 I b=trace[i]/block;if(last[b]==I(i)&&i+1<trace.size()&&(b+1)*block<=length)reclaimed+=block;
 }
 need=max(need,allocated-reclaimed);eligible=eligible&&reclaimed>0;
 }
 }
 I required(bool recycle){return (recycle?need:allocated)+16*MB+I(entries.size())*4096;}
 void extract(bool recycle){
 if(recycle&&!eligible)throw S(L"Space reuse unavailable for this archive.");
 if(available()<required(recycle))throw S(L"Insufficient free space. Estimated minimum: ")+sizeText(required(recycle));
 if(recycle){
 HANDLE h=ReOpenFile(src.h,GENERIC_READ|GENERIC_WRITE|DELETE,0,0);
 if(h==INVALID_HANDLE_VALUE){
 // The read handle denies writes. Reopen exclusively and verify identity.
 BY_HANDLE_FILE_INFORMATION old{},now{};check(GetFileInformationByHandle(src.h,&old));src.close();
 src.h=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE|DELETE,0,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
 check(src.h!=INVALID_HANDLE_VALUE,L"Cannot lock archive");
 check(GetFileInformationByHandle(src.h,&now));
 if(old.dwVolumeSerialNumber!=now.dwVolumeSerialNumber||old.nFileIndexHigh!=now.nFileIndexHigh||old.nFileIndexLow!=now.nFileIndexLow||CompareFileTime(&old.ftLastWriteTime,&now.ftLastWriteTime)||now.nNumberOfLinks!=1||old.dwFileAttributes!=now.dwFileAttributes)throw S(L"Archive changed. Scan again.");
 }else{src.close();src.h=h;}
 }
 check(CreateDirectoryW(folder.c_str(),nullptr),L"Cannot create a new output folder. Check for an existing .extracted folder");
 if(recycle){DWORD n;check(DeviceIoControl(src.h,FSCTL_SET_SPARSE,nullptr,0,nullptr,0,&n,nullptr),L"Cannot enable sparse storage");}
 writing=true;consume=recycle;pass();
 if(recycle){FILE_DISPOSITION_INFO d{TRUE};check(SetFileInformationByHandle(src.h,FileDispositionInfo,&d,sizeof d),L"Output complete but archive cleanup failed");}
 src.close();
 }
};



