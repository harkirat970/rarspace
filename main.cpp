#include "engine.hpp"
#include <uxtheme.h>
#include <thread>
HWND win,openBtn,addr,view,info,mode,action,bar,msg,title,stats;
HFONT font,bold,large;
int dpi;
int px(int n){return MulDiv(n,dpi,96);}
unique_ptr<Job> job;
bool busy=false,ready=false,finished=false;
S failure;
constexpr UINT Finish=WM_APP+1,Update=WM_APP+2;
constexpr COLORREF blue=RGB(0,95,184);
HFONT face(int size,int weight){return CreateFontW(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");}
HWND control(LPCWSTR cls,LPCWSTR text,DWORD style,int id=0,HFONT f=nullptr){
 HWND h=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,0,0,1,1,win,(HMENU)(INT_PTR)id,GetModuleHandle(nullptr),nullptr);
 SendMessage(h,WM_SETFONT,(WPARAM)(f?f:font),0);SetWindowTheme(h,L"Explorer",nullptr);return h;
}
void label(HWND h,const S&s){SetWindowTextW(h,s.c_str());}
void layout(){
 RECT r;GetClientRect(win,&r);int w=r.right,h=r.bottom,m=px(24);
 auto move=[](HWND c,int x,int y,int width,int height){MoveWindow(c,x,y,width,height,TRUE);};
 move(title,m,px(16),px(205),px(38));move(stats,px(232),px(26),w-px(256),px(26));
 move(addr,m,px(65),w-px(200),px(36));move(openBtn,w-px(166),px(63),px(142),px(40));
 move(view,m,px(118),w-2*m,h-px(290));
 ListView_SetColumnWidth(view,0,w-px(342));ListView_SetColumnWidth(view,1,px(120));ListView_SetColumnWidth(view,2,px(144));
 move(info,m,h-px(161),w-2*m,px(25));move(bar,m,h-px(127),w-2*m,px(7));
 move(msg,m,h-px(109),w-2*m,px(26));move(mode,m,h-px(67),w-px(230),px(40));
 move(action,w-px(197),h-px(68),px(173),px(42));
}
bool reuse(){return SendMessage(mode,BM_GETCHECK,0,0)==BST_CHECKED;}
void refresh(){
 if(!ready)return;
 I free=job->available(),need=job->required(reuse());
 label(info,L"Free on drive   "+sizeText(free)+L"         Estimated space needed   "+sizeText(need)+L"         Archive   "+sizeText(job->length));
 label(msg,free<need?L"More space needed. Free at least "+sizeText(need-free)+L" before extracting.":L"Extract to    "+job->folder);
 EnableWindow(action,free>=need);
 label(action,reuse()?L"Extract && delete":L"Extract");
}
void run(S path){
 bool scan=!path.empty(),recycle=!scan&&reuse();
 busy=true;ready=finished=false;failure.clear();
 if(scan){
 ListView_SetItemCount(view,0);job.reset();label(addr,L"  "+path);label(stats,L"Checking archive contents");
 SendMessage(mode,BM_SETCHECK,BST_UNCHECKED,0);label(action,L"Extract");
 }
 for(auto c:{mode,action,openBtn})EnableWindow(c,FALSE);
 label(info,scan?L"Testing archive and calculating space requirements…":L"Extracting files…");
 label(msg,scan?L"Your archive is unchanged.":recycle?L"Reusing space. Keep this computer powered on.":L"Keeping original archive.");
 SendMessage(bar,PBM_SETPOS,0,0);
 thread([=]{
 try{
 if(scan){
 job=make_unique<Job>(path);
 job->progress=[](int percent,S name){SendMessage(win,Update,percent,(LPARAM)name.c_str());};
 job->pass();
 }else job->extract(recycle);
 }catch(const S&e){failure=e;}catch(...){failure=L"Operation failed. Check available memory and drive space.";}
 PostMessage(win,Finish,scan,0);
 }).detach();
}
void choose(){
 wchar_t path[MAX_PATH]={};OPENFILENAMEW dialog{sizeof dialog};dialog.hwndOwner=win;dialog.lpstrFile=path;dialog.nMaxFile=MAX_PATH;
 dialog.lpstrFilter=L"Archives\0*.rar;*.zip;*.7z;*.tar;*.gz;*.xz;*.bz2;*.zst;*.tgz;*.txz;*.tbz2\0All files\0*.*\0";
 dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
 if(GetOpenFileNameW(&dialog))run(path);
}
LRESULT CALLBACK proc(HWND h,UINT u,WPARAM w,LPARAM l){
 try{
 switch(u){
 case WM_CREATE:{
 win=h;dpi=GetDpiForWindow(h);font=face(15,400);bold=face(15,600);large=face(27,600);
 title=control(L"STATIC",L"RarSpace",0,0,large);
 stats=control(L"STATIC",L"RAR    ZIP    7z    TAR    TAR.GZ    TAR.XZ    TAR.BZ2    TAR.ZST",SS_RIGHT|SS_ENDELLIPSIS);
 addr=control(L"STATIC",L"  Drop an archive here or select Browse",SS_CENTERIMAGE|SS_PATHELLIPSIS|SS_NOPREFIX|WS_BORDER);
 openBtn=control(L"BUTTON",L"Browse…",BS_PUSHBUTTON|WS_TABSTOP,1);
 view=control(WC_LISTVIEW,L"",WS_BORDER|LVS_SHAREIMAGELISTS|LVS_REPORT|LVS_OWNERDATA|LVS_SHOWSELALWAYS|LVS_SINGLESEL|WS_TABSTOP);
 ListView_SetExtendedListViewStyle(view,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_LABELTIP);
 int i=0;for(auto name:{L"Name",L"Type",L"Size"}){LVCOLUMN c{};c.mask=LVCF_TEXT|LVCF_FMT;c.pszText=(LPWSTR)name;c.fmt=i==2?LVCFMT_RIGHT:LVCFMT_LEFT;ListView_InsertColumn(view,i,&c);i++;}
 SHFILEINFO si{};auto icons=(HIMAGELIST)SHGetFileInfoW(L"file",FILE_ATTRIBUTE_NORMAL,&si,sizeof si,SHGFI_SYSICONINDEX|SHGFI_SMALLICON|SHGFI_USEFILEATTRIBUTES);
 ListView_SetImageList(view,icons,LVSIL_SMALL);
 info=control(L"STATIC",L"Choose an archive to preview files and check available space.",SS_ENDELLIPSIS,0,bold);
 bar=control(PROGRESS_CLASS,L"",0);msg=control(L"STATIC",L"Files will be extracted into a new folder beside the archive.",SS_PATHELLIPSIS|SS_NOPREFIX);
 mode=control(L"BUTTON",L"Reuse disk space during extraction (permanently deletes archive)",BS_AUTOCHECKBOX|WS_TABSTOP,2);
 action=control(L"BUTTON",L"Extract",BS_OWNERDRAW|WS_TABSTOP,3, bold);
 EnableWindow(mode,FALSE);EnableWindow(action,FALSE);DragAcceptFiles(h,TRUE);return 0;}
 case WM_SIZE:if(view)layout();return 0;
 case WM_GETMINMAXINFO:((MINMAXINFO*)l)->ptMinTrackSize={px(810),px(510)};return 0;
 case WM_CTLCOLORSTATIC:SetTextColor((HDC)w,(HWND)l==title?blue:RGB(36,48,62));SetBkColor((HDC)w,RGB(255,255,255));return (LRESULT)GetStockObject(WHITE_BRUSH);
 case WM_DRAWITEM:{
 auto d=(DRAWITEMSTRUCT*)l;RECT r=d->rcItem;
 auto b=CreateSolidBrush(d->itemState&ODS_DISABLED?RGB(220,226,233):d->itemState&ODS_SELECTED?RGB(0,66,132):blue);
 FillRect(d->hDC,&r,b);DeleteObject(b);SetBkMode(d->hDC,TRANSPARENT);SetTextColor(d->hDC,d->itemState&ODS_DISABLED?RGB(80,90,100):RGB(255,255,255));
 wchar_t text[80];GetWindowTextW(d->hwndItem,text,80);DrawTextW(d->hDC,text,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);if(d->itemState&ODS_FOCUS)DrawFocusRect(d->hDC,&r);return TRUE;}
 case WM_NOTIFY:{
 auto d=(NMLVDISPINFOW*)l;
 if(d->hdr.hwndFrom==view&&d->hdr.code==LVN_GETDISPINFOW&&job&&(ready||finished||busy)){
 auto& item=d->item;if(size_t(item.iItem)>=job->entries.size())break;
 auto& e=job->entries[item.iItem];SHFILEINFO si{};
 SHGetFileInfoW(e.name.c_str(),e.dir?FILE_ATTRIBUTE_DIRECTORY:FILE_ATTRIBUTE_NORMAL,&si,sizeof si,SHGFI_SYSICONINDEX|SHGFI_SMALLICON|SHGFI_TYPENAME|SHGFI_USEFILEATTRIBUTES);
 item.iImage=si.iIcon;
 if(item.mask&LVIF_TEXT){S t=item.iSubItem==0?e.name:item.iSubItem==1?S(si.szTypeName):e.dir?S():e.size<MB?to_wstring(e.size)+L" bytes":sizeText(e.size);lstrcpynW(item.pszText,t.c_str(),item.cchTextMax);}
 return 0;}break;}
 case WM_DROPFILES:{wchar_t p[MAX_PATH]={};auto drop=(HDROP)w;DragQueryFileW(drop,0,p,MAX_PATH);DragFinish(drop);if(!busy&&*p)run(p);return 0;}
 case WM_COMMAND:
 if(busy)return 0;
 if(LOWORD(w)==1)choose();
 if(LOWORD(w)==2)refresh();
 if(LOWORD(w)==3){
 if(finished)ShellExecuteW(h,L"open",job->folder.c_str(),nullptr,nullptr,SW_SHOW);
 else if(ready){
 if(reuse()&&MessageBoxW(h,(L"Permanently destroy this archive during extraction?\n\n"+job->path+L"\n\nA crash, power loss or write error can leave BOTH the archive and output unusable. Only continue if you have a backup or can download it again.").c_str(),L"Confirm permanent deletion",MB_ICONWARNING|MB_YESNO|MB_DEFBUTTON2)!=IDYES)return 0;
 run(L"");}}
 return 0;
 case Update:SendMessage(bar,PBM_SETPOS,w,0);label(msg,(LPCWSTR)l);return 0;
 case Finish:{
 busy=false;EnableWindow(openBtn,TRUE);
 if(!failure.empty()){
 if(job&&job->changed)failure=L"The archive has been partially erased. Restore from backup.\n"+failure;
 ListView_SetItemCount(view,0);job.reset();label(stats,L"Operation stopped");label(info,failure);label(msg,L"Select Browse to choose another archive.");MessageBoxW(h,failure.c_str(),L"RarSpace",MB_ICONERROR);return 0;}
 SendMessage(bar,PBM_SETPOS,100,0);
 label(stats,to_wstring(job->entries.size())+(job->entries.size()==1?L" item     •     ":L" items     •     ")+sizeText(job->total)+L" unpacked");
 if(w){
 ready=true;ListView_SetItemCount(view,job->entries.size());EnableWindow(mode,job->eligible);
 label(mode,job->eligible?L"Reuse disk space during extraction (permanently deletes archive)":L"Space reuse unavailable for this file or drive");refresh();
 }else{
 finished=true;label(info,job->consume?L"Extraction complete. Original archive deleted.":L"Extraction complete. Original archive kept.");label(msg,job->folder);label(action,L"Open folder");EnableWindow(action,TRUE);}
 return 0;}
 case WM_CLOSE:if(busy){MessageBeep(MB_ICONWARNING);return 0;}break;
 case WM_DESTROY:PostQuitMessage(0);return 0;
 }
 }catch(const S&e){MessageBoxW(h,e.c_str(),L"RarSpace",MB_ICONERROR);}
 return DefWindowProcW(h,u,w,l);
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR,int show){
 setlocale(LC_ALL,"");SetProcessDPIAware();dpi=GetDpiForSystem();
 INITCOMMONCONTROLSEX controls{sizeof controls,ICC_LISTVIEW_CLASSES|ICC_PROGRESS_CLASS};InitCommonControlsEx(&controls);
 WNDCLASSW wc{};wc.hInstance=inst;wc.lpfnWndProc=proc;wc.lpszClassName=L"RarSpace";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=(HBRUSH)GetStockObject(WHITE_BRUSH);
 SHFILEINFO si{};SHGetFileInfoW(L"Archive.zip",FILE_ATTRIBUTE_NORMAL,&si,sizeof si,SHGFI_ICON|SHGFI_USEFILEATTRIBUTES);wc.hIcon=si.hIcon;
 RegisterClassW(&wc);auto h=CreateWindowW(wc.lpszClassName,L"RarSpace  |  Archive extractor",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,px(950),px(640),nullptr,nullptr,inst,nullptr);
 if(!h)return 1;layout();ShowWindow(h,show);
 int count;auto args=CommandLineToArgvW(GetCommandLineW(),&count);if(count==2){wchar_t p[MAX_PATH];DWORD n=GetFullPathNameW(args[1],MAX_PATH,p,nullptr);if(n&&n<MAX_PATH)run(p);}LocalFree(args);
 MSG m;while(GetMessageW(&m,nullptr,0,0)>0){if(m.message==WM_KEYDOWN&&m.wParam==VK_RETURN&&GetFocus()==action){SendMessage(action,BM_CLICK,0,0);continue;}if(!IsDialogMessageW(h,&m)){TranslateMessage(&m);DispatchMessageW(&m);}}return 0;
}



