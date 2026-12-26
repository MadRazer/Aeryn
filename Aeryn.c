#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#define WINVER 0x0A00
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <winsock2.h>
#include <windows.h>
#include <powrprof.h>
#include <objbase.h>
#include <shlwapi.h>
#include <appmodel.h>
#include <wctype.h>
#include <commctrl.h>
#include <shellapi.h>
#include <wchar.h>
#include <stdio.h>

#define LOGIN_READY 95
static HWND dock,powerCard;
static HFONT powerFont;
static void closePowerCard(void);
static ULONGLONG startUntil;
static int hover=-1,mode=0,top=0,menuOpen=0,scale=96;
static RECT area,box,screenRect;
static HMONITOR currentScreen;
static HFONT normal,icons,small;
static BOOL english;
#define UI(de,en) (english ? (en) : (de))
static COLORREF accent=RGB(129,246,207);
static int px(int x){return MulDiv(x,scale,96);}
#include <commdlg.h>
#include <shlobj.h>
#define PINS 24
#define DIRECT 12
#define STATUS_WIDTH 280
#define BASE (46+STATUS_WIDTH)
#define HEIGHT 48
static int stepSize=62,spacing=1;
static int glass=1,pinCount;
static WCHAR config[MAX_PATH],paths[PINS][MAX_PATH],names[PINS][MAX_PATH];
static HICON pics[PINS],folderIcon;
static int barWidth=BASE+62;
// Slot zero is always Explorer. Leave at least three movable slots on narrow screens.
static int offset,hold,shownSlots,scrollMax,arrow,partial;
static int bounded(int n,int high){return n<0?0:n>high?high:n;}
static int groupAt(int slot){
 if(slot<0||slot>shownSlots)return -1;
 return slot<=hold?slot:slot+offset;
}
static int slotOf(int group){
 if(group<0)return -1;
 if(group<=hold)return group;
 int slot=group-offset;
 return slot>hold&&slot<=shownSlots?slot:-1;
}
static int appLeft(int slot){
 return 46+stepSize*slot+(slot>hold?arrow:0);
}
static void layoutScroll(int total,int visible,int pins){
 shownSlots=visible;hold=bounded(visible-3,pins);
 scrollMax=visible?total-visible:0;
 offset=bounded(offset,scrollMax);
 arrow=scrollMax?18:0;
 if(!scrollMax)partial=0;
}
static int slide(int by){
 int before=offset;
 offset=bounded(offset+by,scrollMax);
 return offset-before;
}
static int wheelSteps(int delta){
 if((partial<0&&delta>0)||(partial>0&&delta<0))partial=0;
 partial+=delta;
 int steps=partial/120;partial%=120;return steps;
}
// Keep a diagonal precision-touchpad gesture on one axis until it pauses.
static int wheelAxis=-1;
static unsigned long long wheelTime;
static int gestureSteps(int horizontal,int delta,unsigned long long now){
 if(!delta)return 0;
 if(wheelAxis<0||now-wheelTime>170){wheelAxis=horizontal;partial=0;}
 if(horizontal!=wheelAxis)return 0;
 wheelTime=now;
 return wheelSteps(horizontal?delta:-delta);
}
static int hit(POINT p){
 if(!PtInRect(&box,p))return -1;
 int x=p.x-box.left;
 if(x<px(46))return 30;
 if(x<px(46+stepSize))return 0;
 int end=barWidth-STATUS_WIDTH;
 if(arrow&&x>=px(appLeft(hold)+stepSize)&&x<px(appLeft(hold+1)))return 40;
 for(int j=1;j<=shownSlots;j++)if(x<px(appLeft(j)+stepSize))return 9+j;
 if(arrow&&x<px(end))return 41;
 if(x<px(end+34))return 5;
 if(x<px(end+80))return 2;
 if(x<px(end+166))return 4;
 if(x<px(end+200))return 32;
 if(x<px(end+236))return 31;
 return 3;
}
static int slotHit(int i){return i==0?0:(i>=10&&i<=9+DIRECT?i-9:-1);}
static int groupHit(int i){return groupAt(slotHit(i));}
static BOOL appId(LPCWSTR key){
 if(key[0]!=L'@'||!wcschr(key,L'!')||!key[1])return FALSE;
 for(const WCHAR *p=key+1;*p;p++)if(!iswalnum(*p)&&!wcschr(L"._-!",*p))return FALSE;
 return TRUE;
}
static BOOL validExe(LPCWSTR key){
 int n=lstrlen(key);
 return n>=7&&key[1]==':'&&key[2]=='\\'&&!lstrcmpi(key+n-4,L".exe");
}
static LPCWSTR leaf(LPCWSTR path){
 LPCWSTR s=wcsrchr(path,L'\\');return s?s+1:path;
}
static void save(void){
 if(!config[0])return;
 WCHAR buf[64];
 swprintf(buf,64,L"%d%d%d%d",mode,top,glass,accent==RGB(199,166,255));
 BOOL ok=WritePrivateProfileString(L"Dock",L"Layout",buf,config);
 WCHAR value[]={L'0'+spacing,0};
 ok &= WritePrivateProfileString(L"Dock",L"Spacing",value,config);
 ok &= WritePrivateProfileString(L"Dock",L"English",english?L"1":L"0",config);
 for(int i=0;i<PINS;i++){
  WCHAR key[]={L'A'+i,0};
  ok &= WritePrivateProfileString(L"Pins",key,i<pinCount?paths[i]:NULL,config);
 }
 if(!ok)MessageBox(dock,UI(L"Einstellungen konnten nicht gespeichert werden.",L"Settings could not be saved."),L"Aeryn",MB_OK);
}
static int pinFor(LPCWSTR path){
 for(int i=0;i<pinCount;i++)if(!lstrcmpi(paths[i],path))return i;
 return -1;
}
static BOOL pendingChat(LPCWSTR path){return !lstrcmp(path,L"#ChatGPTDesktop")||!lstrcmp(path,L"#ChatGPTWeb");}
static BOOL nativeChat(LPCWSTR path){
 return (appId(path)&&!_wcsnicmp(path,L"@OpenAI.ChatGPT",15))||
        (validExe(path)&&!lstrcmpi(leaf(path),L"ChatGPT.exe"));
}
static BOOL addPin(LPCWSTR path){
 if(path&&pendingChat(path))path=L"#ChatGPTDesktop";
 if(!path||pinCount>=PINS||pinFor(path)>=0||(!validExe(path)&&!appId(path)&&!pendingChat(path)))return FALSE;
 int i=pinCount++;lstrcpyn(paths[i],path,MAX_PATH);pics[i]=NULL;
 if(pendingChat(path)){lstrcpy(names[i],L"ChatGPT Desktop");return TRUE;}
 SHFILEINFO info={0};PIDLIST_ABSOLUTE id=NULL;
 if(appId(path)){
  WCHAR uri[300];swprintf(uri,300,L"shell:AppsFolder\\%ls",path+1);
  if(SUCCEEDED(SHParseDisplayName(uri,NULL,&id,0,NULL))){
   SHGetFileInfo((LPCWSTR)id,0,&info,sizeof info,SHGFI_PIDL|SHGFI_ICON|SHGFI_DISPLAYNAME|SHGFI_LARGEICON);
   CoTaskMemFree(id);
  }
 }else SHGetFileInfo(path,0,&info,sizeof info,SHGFI_ICON|SHGFI_DISPLAYNAME|SHGFI_LARGEICON);
 pics[i]=info.hIcon;lstrcpyn(names[i],info.szDisplayName[0]?info.szDisplayName:leaf(path),MAX_PATH);
 return TRUE;
}
static void removePin(int i){
 if(i<0||i>=pinCount)return;
 if(pics[i])DestroyIcon(pics[i]);
 for(int j=i;j+1<pinCount;j++){
  lstrcpy(paths[j],paths[j+1]);lstrcpy(names[j],names[j+1]);pics[j]=pics[j+1];
 }
 --pinCount;paths[pinCount][0]=0;pics[pinCount]=NULL;
}
static void swapPins(int a,int b){
 if(a<0||b<0||a>=pinCount||b>=pinCount)return;
 WCHAR tmp[MAX_PATH];HICON ic=pics[a];pics[a]=pics[b];pics[b]=ic;
 lstrcpy(tmp,paths[a]);lstrcpy(paths[a],paths[b]);lstrcpy(paths[b],tmp);
 lstrcpy(tmp,names[a]);lstrcpy(names[a],names[b]);lstrcpy(names[b],tmp);
}
static void movePin(int from,int to){
 if(from<0||from>=pinCount||to<0||to>=pinCount)return;
 int step=from<to?1:-1;
 while(from!=to){swapPins(from,from+step);from+=step;}
}
static void pinChat(void);
static BOOL launchPackaged(LPCWSTR id){
 IApplicationActivationManager *manager=NULL;
 HRESULT hr=CoCreateInstance(&CLSID_ApplicationActivationManager,NULL,CLSCTX_LOCAL_SERVER,
      &IID_IApplicationActivationManager,(void**)&manager);
 if(FAILED(hr))return FALSE;
 DWORD pid=0;CoAllowSetForegroundWindow((IUnknown*)manager,NULL);
 hr=IApplicationActivationManager_ActivateApplication(manager,id,NULL,AO_NONE,&pid);
 IApplicationActivationManager_Release(manager);return SUCCEEDED(hr);
}
static void launchPin(int i){
 if(i<0||i>=pinCount)return;
 if(pendingChat(paths[i])){
  pinChat();save();
  if(pendingChat(paths[i])){
   MessageBoxW(dock,UI(L"Die ChatGPT-Desktop-App wurde nicht gefunden. Bitte einmal im Windows-Startmenü öffnen. Aeryn prüft das laufende Fenster und übernimmt die App.",L"ChatGPT Desktop was not found. Open it once from the Windows Start menu so Aeryn can detect the running app."),L"ChatGPT Desktop",MB_OK|MB_ICONINFORMATION);
   return;
  }
 }
 WCHAR uri[300];LPCWSTR file=paths[i];
 if(appId(file)){
  if(launchPackaged(file+1))return;
  swprintf(uri,300,L"shell:AppsFolder\\%ls",file+1);file=uri;
 }
 if((INT_PTR)ShellExecute(dock,L"open",file,NULL,NULL,SW_SHOWNORMAL)<=32)
  MessageBox(dock,UI(L"App nicht gefunden. Bitte die App öffnen und das laufende Symbol neu anheften.",L"App not found. Open the app and pin its running icon again."),L"Aeryn",MB_OK);
}
static void detectExe(LPCWSTR exe){
 WCHAR k[180],path[MAX_PATH];
 swprintf(k,180,L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\%ls",exe);
 HKEY roots[]={HKEY_CURRENT_USER,HKEY_LOCAL_MACHINE};
 for(int j=0;j<2;j++){
  DWORD bytes=sizeof path;
  if(RegGetValue(roots[j],k,NULL,RRF_RT_REG_SZ|RRF_RT_REG_EXPAND_SZ,NULL,path,&bytes)==ERROR_SUCCESS){
   PathUnquoteSpaces(path);
   if(!lstrcmpi(exe,L"ChatGPT.exe")&&lstrcmpi(leaf(path),exe))continue;
   if(validExe(path)&&GetFileAttributes(path)!=INVALID_FILE_ATTRIBUTES){addPin(path);return;}
  }
 }
}
// Enumerate registered applications instead of guessing a versioned WindowsApps path.
static BOOL chatLabel(LPCWSTR name){
 return name&&(!lstrcmpi(name,L"ChatGPT")||!lstrcmpi(name,L"ChatGPT Desktop"));
}
static BOOL chatPackage(LPCWSTR id,LPCWSTR display){
 if(!id||!wcschr(id,L'!'))return FALSE;
 if(!_wcsnicmp(id,L"OpenAI.ChatGPT",14))return TRUE;
 return !_wcsnicmp(id,L"OpenAI.",7)&&chatLabel(display);
}
static void detectChat(void){
 IShellItem *folder=NULL;IEnumShellItems *items=NULL;
 if(FAILED(SHCreateItemFromParsingName(L"shell:AppsFolder",NULL,&IID_IShellItem,(void**)&folder)))return;
 if(SUCCEEDED(IShellItem_BindToHandler(folder,NULL,&BHID_EnumItems,&IID_IEnumShellItems,(void**)&items))){
  IShellItem *item=NULL;ULONG fetched;
  while(IEnumShellItems_Next(items,1,&item,&fetched)==S_OK){
   PWSTR path=NULL,display=NULL;BOOL found=FALSE;
   if(SUCCEEDED(IShellItem_GetDisplayName(item,SIGDN_PARENTRELATIVEPARSING,&path))&&path){
    if(!_wcsnicmp(path,L"OpenAI.",7)){
     IShellItem_GetDisplayName(item,SIGDN_NORMALDISPLAY,&display);
     if(chatPackage(path,display)&&lstrlen(path)<MAX_PATH-1){
      WCHAR key[MAX_PATH];swprintf(key,MAX_PATH,L"@%ls",path);
      found=addPin(key);
      if(found)lstrcpy(names[pinCount-1],L"ChatGPT");
     }
     CoTaskMemFree(display);
    }
    CoTaskMemFree(path);
   }
   IShellItem_Release(item);if(found)break;
  }
  IEnumShellItems_Release(items);
 }
 IShellItem_Release(folder);
}
static BOOL detectStoreChat(void){
 UINT32 count=0,len=0;
 LPCWSTR family=L"OpenAI.ChatGPT-Desktop_2p2nqsd0c76g0";
 if(GetPackagesByPackageFamily(family,&count,NULL,&len,NULL)!=ERROR_INSUFFICIENT_BUFFER||
    !count||count>256||!len||len>65536)return FALSE;
 PWSTR *ids=calloc(count,sizeof(*ids));WCHAR *buf=calloc(len,sizeof(*buf));BOOL found=FALSE;
 if(ids&&buf&&GetPackagesByPackageFamily(family,&count,ids,&len,buf)==ERROR_SUCCESS){
  for(UINT32 i=0;i<count&&!found;i++){
   PACKAGE_INFO_REFERENCE ref={0};
   if(OpenPackageInfoByFullName(ids[i],0,&ref)!=ERROR_SUCCESS)continue;
   UINT32 bytes=0,num=0;
   if(GetPackageApplicationIds(ref,&bytes,NULL,&num)==ERROR_INSUFFICIENT_BUFFER&&bytes&&bytes<=65536){
    BYTE *raw=calloc(1,bytes);
    if(raw&&GetPackageApplicationIds(ref,&bytes,raw,&num)==ERROR_SUCCESS&&num&&num<=bytes/sizeof(PWSTR)){
     PWSTR *apps=(PWSTR*)raw;
     for(UINT32 j=0;j<num&&!found;j++){
      if(!apps[j]||lstrlen(apps[j])>=MAX_PATH-1||!chatPackage(apps[j],NULL))continue;
      if(num>1&&!StrStrIW(apps[j],L"!ChatGPT"))continue;
      WCHAR key[MAX_PATH];swprintf(key,MAX_PATH,L"@%ls",apps[j]);found=addPin(key);
     }
    }
    free(raw);
   }
   ClosePackageInfo(ref);
  }
 }
 free(ids);free(buf);return found;
}
static int chatIndex(void){
 for(int i=0;i<pinCount;i++)if(nativeChat(paths[i])||pendingChat(paths[i])||(appId(paths[i])&&!_wcsnicmp(paths[i],L"@OpenAI.",8)&&chatLabel(names[i])))return i;
 return -1;
}
static void pinChat(void){
 int index=chatIndex();
 if(index>=0&&!pendingChat(paths[index]))return;
 if(index>=0){
  removePin(index);
  int existing=chatIndex();
  if(existing>=0){movePin(existing,index<pinCount?index:pinCount-1);return;}
 }
 int before=pinCount;detectChat();
 if(pinCount==before)detectStoreChat();
 if(pinCount==before)detectExe(L"ChatGPT.exe");
 if(pinCount==before)addPin(L"#ChatGPTDesktop");
 if(index>=0)movePin(pinCount-1,index);
}
static void defaults(void){
 WCHAR path[MAX_PATH];DWORD n=MAX_PATH;
 if(AssocQueryString(ASSOCF_IS_PROTOCOL,ASSOCSTR_EXECUTABLE,L"https",L"open",path,&n)==S_OK)addPin(path);
 pinChat();
 detectExe(L"WINWORD.EXE");detectExe(L"EXCEL.EXE");
}
static void load(void){
 WCHAR file[MAX_PATH];UINT n=GetWindowsDirectory(file,MAX_PATH);
 if(n&&n<MAX_PATH-16){lstrcat(file,L"\\explorer.exe");ExtractIconEx(file,0,&folderIcon,NULL,1);}
 if(FAILED(SHGetFolderPath(NULL,CSIDL_LOCAL_APPDATA,NULL,0,config))||lstrlen(config)>220){config[0]=0;return;}
 WCHAR legacy[MAX_PATH];lstrcpy(legacy,config);lstrcat(legacy,L"\\MintDock08.ini");
 lstrcat(config,L"\\Aeryn.ini");
 if(GetFileAttributesW(config)==INVALID_FILE_ATTRIBUTES&&GetFileAttributesW(legacy)!=INVALID_FILE_ATTRIBUTES){
  if(!CopyFileW(legacy,config,TRUE)&&GetLastError()!=ERROR_FILE_EXISTS){
   MessageBoxW(NULL,UI(L"Alte Einstellungen konnten nicht kopiert werden. Die bisherige Datei bleibt erhalten.",L"Could not import your settings. The original file is unchanged."),L"Aeryn",MB_OK|MB_ICONWARNING);
  }
 }
 HANDLE h=CreateFile(config,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
 if(h!=INVALID_HANDLE_VALUE){DWORD written;WORD bom=0xfeff;WriteFile(h,&bom,2,&written,NULL);CloseHandle(h);}
 WCHAR buf[MAX_PATH];
 if(config[0])english=GetPrivateProfileInt(L"Dock",L"English",english,config)!=0;
 GetPrivateProfileString(L"Dock",L"Layout",L"",buf,MAX_PATH,config);
 if(lstrlen(buf)!=4){defaults();save();return;}
 int setting=GetPrivateProfileInt(L"Dock",L"Spacing",1,config);
 spacing=setting>=0&&setting<=2?setting:1;
 mode=buf[0]=='1'?1:buf[0]=='2'?2:0;top=buf[1]=='1';glass=buf[2]=='1';
 if(buf[3]=='1')accent=RGB(199,166,255);
 for(int i=0;i<PINS;i++){
  WCHAR key[]={L'A'+i,0};
  GetPrivateProfileString(L"Pins",key,L"",buf,MAX_PATH,config);addPin(buf);
 }
}
static void choose(void){
 WCHAR file[MAX_PATH]={0};OPENFILENAME o={0};o.lStructSize=sizeof o;o.hwndOwner=dock;
 o.lpstrFile=file;o.nMaxFile=MAX_PATH;o.lpstrTitle=UI(L"Programm anheften",L"Pin an app");
 o.lpstrFilter=UI(L"Anwendungen (*.exe)\0*.exe\0\0",L"Applications (*.exe)\0*.exe\0\0");o.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
 menuOpen=1;
 if(GetOpenFileName(&o)&&!addPin(file))MessageBox(dock,UI(L"Bereits angeheftet oder kein freier Platz.",L"Already pinned or no free slots."),L"Aeryn",MB_OK);
 menuOpen=0;
}

#include <psapi.h>
enum { ANIMATE=1, CLOCK, GRACE, CHECK, SAMPLE, REFRESH };
static BOOL compact,tracking;
static HWINEVENTHOOK hooks[3],positionHook;
static HWND watched;
static DWORD watchedThread;
#include <dwmapi.h>
static BOOL asleep,full,fallback,ready,animOK;
#include <ws2tcpip.h>
#include <netioapi.h>
#include <iphlpapi.h>
#include <wlanapi.h>
#include <initguid.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#define STATUS_TIMER 107
#define VOLUME_TIP 108
static int level=-1,volumeRemainder;
static BOOL muted,volumeTip,economy,readingStatus;
static WCHAR networkGlyph[2]={0xE839,0};
static ULONGLONG lastNetwork;
static int nextLevel(int old,int steps){return bounded(old+2*steps,100);}
static void audioState(int steps,BOOL toggle){
 IMMDeviceEnumerator *devices=NULL;IMMDevice *device=NULL;IAudioEndpointVolume *volume=NULL;
 int old=level;BOOL was=muted;
 float scalar=0;BOOL mute=FALSE;
 if(FAILED(CoCreateInstance(&CLSID_MMDeviceEnumerator,NULL,CLSCTX_INPROC_SERVER,
  &IID_IMMDeviceEnumerator,(void**)&devices)))goto done;
 if(FAILED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(devices,eRender,eMultimedia,&device)))goto done;
 if(FAILED(IMMDevice_Activate(device,&IID_IAudioEndpointVolume,CLSCTX_ALL,NULL,(void**)&volume)))goto done;
 if(FAILED(IAudioEndpointVolume_GetMasterVolumeLevelScalar(volume,&scalar))||
    FAILED(IAudioEndpointVolume_GetMute(volume,&mute)))goto done;
 level=(int)(100*scalar+0.5f);muted=mute;
 if(steps){
  int target=nextLevel(level,steps);
  if(SUCCEEDED(IAudioEndpointVolume_SetMasterVolumeLevelScalar(volume,target/100.0f,NULL))){
   level=target;if(muted&&steps>0)toggle=TRUE;
  }
 }
 if(toggle&&SUCCEEDED(IAudioEndpointVolume_SetMute(volume,!muted,NULL)))muted=!muted;
 if(steps||toggle){volumeTip=TRUE;SetTimer(dock,VOLUME_TIP,950,NULL);}
done:
 if(volume)IAudioEndpointVolume_Release(volume);else level=-1;
 if(device)IMMDevice_Release(device);
 if(devices)IMMDeviceEnumerator_Release(devices);
 if(old!=level||was!=muted||steps||toggle)InvalidateRect(dock,NULL,FALSE);
}
static int signalGlyph(int quality){
 if(quality<0)return 0xE701;
 return quality<26?0xE872:quality<51?0xE873:quality<76?0xE874:0xE701;
}
static int wifiStrength(GUID id){
 HANDLE client=NULL;DWORD version=0,size=0;PVOID data=NULL;int q=-1;
 if(WlanOpenHandle(2,NULL,&version,&client)!=ERROR_SUCCESS)return q;
 if(WlanQueryInterface(client,&id,wlan_intf_opcode_rssi,NULL,&size,&data,NULL)==ERROR_SUCCESS&&data){
  if(size>=sizeof(LONG)){
   LONG dbm=*(LONG*)data;
   if(dbm<0&&dbm>=-120)q=bounded((dbm+100)*2,100);
  }
  WlanFreeMemory(data);
 }
 WlanCloseHandle(client,NULL);return q;
}
static void readStatus(void){
 if(asleep||full||compact||menuOpen)return;
 audioState(0,FALSE);
 ULONGLONG now=GetTickCount64();
 if(lastNetwork&&now-lastNetwork<(economy?15000u:5000u))return;
 lastNetwork=now;
 PMIB_IF_TABLE2 table=NULL;
 if(GetIfTable2(&table)!=NO_ERROR)return;
 BOOL wifi=FALSE,lan=FALSE;GUID id={0};
 for(ULONG i=0;i<table->NumEntries;i++){
  MIB_IF_ROW2 *row=&table->Table[i];
  if(row->OperStatus!=IfOperStatusUp||!row->InterfaceAndOperStatusFlags.HardwareInterface)continue;
  if(row->Type==IF_TYPE_IEEE80211){wifi=TRUE;id=row->InterfaceGuid;}
  if(row->Type==IF_TYPE_ETHERNET_CSMACD)lan=TRUE;
 }
 FreeMibTable(table);
 WCHAR next=lan?0xE839:wifi?signalGlyph(wifiStrength(id)):0xE774;
 if(networkGlyph[0]!=next){networkGlyph[0]=next;InvalidateRect(dock,NULL,FALSE);}
}
static void statusUpdate(void){
 if(readingStatus)return;
 readingStatus=TRUE;readStatus();readingStatus=FALSE;
}
static void statusTimer(void){
 KillTimer(dock,STATUS_TIMER);
 if(!asleep&&!compact&&!full){statusUpdate();SetTimer(dock,STATUS_TIMER,economy?5000:1800,NULL);}
}

static HPOWERNOTIFY displayNotice;
static const GUID displayState={0x6fe69556,0x704a,0x47a0,{0x8f,0x24,0xc2,0x8d,0x93,0x6f,0xda,0x47}};
static HDC canvas;
static HBITMAP surface;
static HGDIOBJ oldSurface;

static int magnify[DIRECT+1];
static int dragGroup=-1,dragTarget=-1;
static POINT dragStart;
static void releaseCanvas(void){
 if(!canvas)return;
 if(oldSurface)SelectObject(canvas,oldSurface);
 DeleteDC(canvas);if(surface)DeleteObject(surface);
 canvas=NULL;surface=NULL;oldSurface=NULL;
}
static HDC buffer(HDC dc){
 if(!canvas){
  canvas=CreateCompatibleDC(dc);
  if(!canvas)return NULL;
  surface=CreateCompatibleBitmap(dc,px(BASE+(DIRECT+1)*72+36),px(HEIGHT));
  if(!surface){releaseCanvas();return NULL;}
  oldSurface=SelectObject(canvas,surface);
  if(!oldSurface){releaseCanvas();return NULL;}
 }
 return canvas;
}
static BOOL fills(RECT f,int w,int h,BOOL standardMax){
 return !standardMax && f.left<=0 && f.top<=0 && f.right>=w && f.bottom>=h;
}
static BOOL fullscreen(HWND fg,RECT f){
 LONG_PTR style=GetWindowLongPtr(fg,GWL_STYLE);
 BOOL standardMax=IsZoomed(fg)&&((style&WS_CAPTION)==WS_CAPTION);
 RECT bounds;
 if(SUCCEEDED(DwmGetWindowAttribute(fg,DWMWA_EXTENDED_FRAME_BOUNDS,&bounds,sizeof bounds)))f=bounds;
 OffsetRect(&f,-screenRect.left,-screenRect.top);
 return fills(f,screenRect.right-screenRect.left,screenRect.bottom-screenRect.top,standardMax);
}
static void motionPrefs(void){
 SYSTEM_POWER_STATUS bat;BOOL ok=TRUE;
 SystemParametersInfo(SPI_GETCLIENTAREAANIMATION,0,&ok,0);
 economy=GetSystemPowerStatus(&bat)&&(bat.SystemStatusFlag==1||bat.ACLineStatus==0);
 animOK=ok&&!economy;
 if(ready&&!asleep){statusTimer();if(!animOK)ZeroMemory(magnify,sizeof magnify);}
}
#define ZOOM_TIMER 7
static void advanceZoom(void){
 if(asleep||full)return;
 int focus=animOK&&!compact?slotHit(hover):-1;
 // Reset the old slot immediately, even during a fast pointer sweep.
 for(int i=0;i<=DIRECT;i++){
  if(i!=focus)magnify[i]=0;
  else if(magnify[i]<3)magnify[i]++;
 }
 BOOL more=focus>=0&&magnify[focus]<3;
 if(more)SetTimer(dock,ZOOM_TIMER,26,NULL);else KillTimer(dock,ZOOM_TIMER);
 if(!compact&&!full)InvalidateRect(dock,NULL,FALSE);
}
static int fadeDir,fadeStep=8;
static BYTE opacity(int step){
 int ceiling=glass?227:255;
 int distance=8-bounded(step,8);
 return (BYTE)(ceiling-(ceiling-40)*distance*distance/64);
}
static void stopFade(void){
 KillTimer(dock,ANIMATE);fadeDir=0;fadeStep=8;
 SetLayeredWindowAttributes(dock,0,opacity(8),LWA_ALPHA);
}
static void clearMotion(void){stopFade();
 KillTimer(dock,ZOOM_TIMER);KillTimer(dock,ANIMATE);
 ZeroMemory(magnify,sizeof magnify);hover=-1;
}

static UINT paints,checks;
static void queueRefresh(void){
 if(dock && !asleep && !menuOpen)SetTimer(dock,REFRESH,45,NULL);
}
// Observe only window lifecycle events, without injecting code into other apps.
#define MAXTASKS 512

typedef struct {HWND win; DWORD pid; HICON icon;} Task;
static Task tasks[MAXTASKS],fresh[MAXTASKS],ordered[MAXTASKS];
static int count,total,slots;
static HWND active,pressed;
static UINT shellEvent;
static BOOL dirty=TRUE,busy;
static BOOL CALLBACK collect(HWND win,LPARAM unused){
 if(win==dock||!IsWindowVisible(win)||win==GetShellWindow())return TRUE;
 LONG_PTR ex=GetWindowLongPtr(win,GWL_EXSTYLE);
 if((ex&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE))||
    (GetWindow(win,GW_OWNER)&&!(ex&WS_EX_APPWINDOW)))return TRUE;
 DWORD cloak=0;
 if(SUCCEEDED(DwmGetWindowAttribute(win,DWMWA_CLOAKED,&cloak,sizeof cloak))&&cloak)return TRUE;
 WCHAR cls[100]={0};GetClassName(win,cls,100);
 if(!lstrcmp(cls,L"Progman")||!lstrcmp(cls,L"WorkerW")||!lstrcmp(cls,L"Shell_TrayWnd")||
    !lstrcmp(cls,L"Shell_SecondaryTrayWnd")||!GetWindowTextLength(win))return TRUE;
 DWORD pid=0;GetWindowThreadProcessId(win,&pid);
 fresh[total++]=(Task){win,pid,NULL};
 return total<MAXTASKS;
}
static HICON readIcon(HWND win){
 DWORD_PTR value=0;
 SendMessageTimeout(win,WM_GETICON,ICON_BIG,scale,SMTO_ABORTIFHUNG|SMTO_BLOCK,25,&value);
 if(!value)value=GetClassLongPtr(win,GCLP_HICON);
 if(!value)value=GetClassLongPtr(win,GCLP_HICONSM);
 if(!value)value=(DWORD_PTR)LoadIcon(NULL,IDI_APPLICATION);
 return CopyIcon((HICON)value);
}
static BOOL same(Task a,Task b){return a.win==b.win&&a.pid==b.pid;}
// Index 0 is reserved for Explorer even when it has no open window.
static int groupCount,groupOf[MAXTASKS],first[MAXTASKS+PINS+1],members[MAXTASKS+PINS+1];
static WCHAR identity[MAXTASKS][MAX_PATH];
static void classify(int index){
 Task *item=&tasks[index];
 WCHAR cls[100]={0};GetClassName(item->win,cls,100);
 WCHAR *key=identity[index];
 if(!lstrcmp(cls,L"CabinetWClass")||!lstrcmp(cls,L"ExploreWClass")){
  lstrcpy(key,L"#Explorer");return;
 }
 if(!lstrcmp(cls,L"ApplicationFrameWindow")){
  swprintf(key,MAX_PATH,L"frame:%p",(void*)item->win);return;
 }
 for(int j=0;j<index;j++)if(tasks[j].pid==item->pid&&identity[j][0]!=L'#'){
  lstrcpy(key,identity[j]);return;
 }
 HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,item->pid);
 UINT32 chars=MAX_PATH-1;
 if(h&&GetApplicationUserModelId(h,&chars,key+1)==ERROR_SUCCESS){
  key[0]=L'@';if(appId(key)){CloseHandle(h);return;}
 }
 DWORD n=MAX_PATH;
 BOOL ok=h&&QueryFullProcessImageName(h,0,key,&n);
 if(h)CloseHandle(h);
 if(!ok)swprintf(key,MAX_PATH,L"pid:%lu",(unsigned long)item->pid);
}
static BOOL runningChat(int j){
 if(nativeChat(identity[j]))return TRUE;
 if(!appId(identity[j])||_wcsnicmp(identity[j],L"@OpenAI.",8))return FALSE;
 HANDLE h=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,tasks[j].pid);
 if(!h)return FALSE;
 WCHAR path[MAX_PATH];DWORD n=MAX_PATH;
 BOOL match=QueryFullProcessImageName(h,0,path,&n)&&nativeChat(path);
 CloseHandle(h);return match;
}
static void regroup(void){
 groupCount=pinCount;
 for(int i=0;i<=MAXTASKS+PINS;i++){members[i]=0;first[i]=-1;}
 for(int i=0;i<count;i++){
  int g=0;
  if(lstrcmpi(identity[i],L"#Explorer")){
   g=pinFor(identity[i])+1;
   if(!g&&nativeChat(identity[i]))g=chatIndex()+1;
   if(!g){
    for(g=pinCount+1;g<=groupCount;g++)if(!lstrcmpi(identity[first[g]],identity[i]))break;
    if(g>groupCount)groupCount=g;
   }
  }
  groupOf[i]=g;if(!members[g])first[g]=i;members[g]++;
 }
}
static int capacity(int width){int n=(width-BASE-20)/44-1;return n<0?0:n>DIRECT?DIRECT:n;}
static void sizeDock(int width,int visible){
 int available=(width-BASE-20-2*arrow)/(visible+1);
 int requested=52+10*spacing;
 stepSize=available<26?26:(available<requested?available:requested);
 barWidth=BASE+(visible+1)*stepSize+2*arrow;
}
static void closePreview(void);
static int previewGroup=-1;
static void visibleIcons(void){
 for(int slot=1;slot<=slots;slot++){
  int g=groupAt(slot);
  if(!members[g])continue;
  Task *item=&tasks[first[g]];
  if(!item->icon)item->icon=readIcon(item->win);
 }
}
static void refreshTasks(int width){
 if(busy)return;
 busy=TRUE;dirty=FALSE;total=0;
 EnumWindows(collect,0);
 int n=0;
 // Preserve position across changes of the foreground window.
 for(int i=0;i<count;i++){
  int j=0;while(j<total&&!same(tasks[i],fresh[j]))j++;
  if(j==total){if(tasks[i].icon)DestroyIcon(tasks[i].icon);}
  else{ordered[n++]=tasks[i];fresh[j].win=NULL;}
 }
 for(int j=0;j<total;j++)if(fresh[j].win)ordered[n++]=fresh[j];
 count=n;CopyMemory(tasks,ordered,n*sizeof(Task));
 for(int i=0;i<count;i++)classify(i);
 int web=pinFor(L"#ChatGPTDesktop");
 if(web>=0)for(int j=0;j<count;j++)if(runningChat(j)){
  removePin(web);
  if(addPin(identity[j]))movePin(pinCount-1,web);
  save();break;
 }
 regroup();
 int limit=capacity(width);
 slots=groupCount<limit?groupCount:limit;

 layoutScroll(groupCount,slots,pinCount);
 HWND fg=GetForegroundWindow();
 if(previewGroup<0&&fg!=active&&scrollMax&&!menuOpen&&dragGroup<0){
  for(int i=0;i<count;i++)if(tasks[i].win==fg){
   int g=groupOf[i];
   if(slotOf(g)<0)offset=bounded(g<=hold+offset?g-hold-1:g-slots,scrollMax);
   break;
  }
 }

 visibleIcons();
 active=fg;busy=FALSE;
 InvalidateRect(dock,NULL,FALSE);
}
static void activateTask(Task task,BOOL toggle){
 DWORD pid=0;GetWindowThreadProcessId(task.win,&pid);
 if(!pid||pid!=task.pid||!IsWindowVisible(task.win))return;
 if(toggle&&task.win==GetForegroundWindow()&&!IsIconic(task.win)){
  ShowWindowAsync(task.win,SW_MINIMIZE);return;
 }
 if(IsIconic(task.win))ShowWindowAsync(task.win,SW_RESTORE);
 HWND target=GetLastActivePopup(task.win);
 if(!target||!IsWindowVisible(target))target=task.win;
 if(!SetForegroundWindow(target))FlashWindow(target,TRUE);
}
static void taskMenu(int group){
 if(menuOpen||busy)return;
 if(group>=0&&members[group]==1){activateTask(tasks[first[group]],TRUE);dirty=TRUE;queueRefresh();return;}
 menuOpen=1;
 HMENU m=CreatePopupMenu();
 for(int i=0;i<count;i++){
  if(group>=0&&groupOf[i]!=group)continue;
  WCHAR text[128]={0};GetWindowText(tasks[i].win,text,120);
  for(WCHAR *p=text;*p;p++)if(*p==L'&'||*p==L'\t')*p=L' ';
  AppendMenu(m,MF_STRING|(tasks[i].win==active?MF_CHECKED:0),i+1,text[0]?text:UI(L"Fenster",L"Window"));
 }
 if(!count)AppendMenu(m,MF_GRAYED,0,UI(L"Keine offenen Fenster",L"No open windows"));
 POINT p;GetCursorPos(&p);SetForegroundWindow(dock);
 int id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,dock,NULL);
 DestroyMenu(m);menuOpen=0;
 if(id>0&&id<=count)activateTask(tasks[id-1],FALSE);
 else if(active&&active!=dock&&IsWindow(active))SetForegroundWindow(active);
 dirty=TRUE;queueRefresh();
}
// Limit taskbar changes to the primary Explorer window. No service or startup entry.
#define TRAY_TIMER 12
#define BAR_SETTLE 13
#define BAR_HOTKEY 70
static HANDLE guardProcess,finishGuard;
static UINT savedFlags;
static BOOL replacing,showTray,hotkeyOK;
static HWND primaryBar(void){return FindWindow(L"Shell_TrayWnd",NULL);}
static HWINEVENTHOOK barHook;
static HWND watchedBar;
static void CALLBACK onBarShow(HWINEVENTHOOK hook,DWORD event,HWND win,LONG obj,LONG child,DWORD tid,DWORD when){
 if(replacing&&!showTray&&!asleep&&win==watchedBar&&obj==OBJID_WINDOW&&child==CHILDID_SELF)
  SetTimer(dock,BAR_SETTLE,25,NULL);
}
static void observeBar(HWND t){
 if(watchedBar==t)return;
 if(barHook)UnhookWinEvent(barHook);
 watchedBar=t;barHook=NULL;
 if(t){
  DWORD tid=GetWindowThreadProcessId(t,NULL);
  if(tid)barHook=SetWinEventHook(EVENT_OBJECT_SHOW,EVENT_OBJECT_SHOW,NULL,onBarShow,0,tid,
   WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
 }
}
static UINT readFlags(HWND taskbar){
 APPBARDATA d={0};d.cbSize=sizeof d;d.hWnd=taskbar;
 return (UINT)SHAppBarMessage(ABM_GETSTATE,&d)&(ABS_AUTOHIDE|ABS_ALWAYSONTOP);
}
static void putFlags(HWND taskbar,UINT flags){
 APPBARDATA d={0};d.cbSize=sizeof d;d.hWnd=taskbar;d.lParam=flags;
 if(readFlags(taskbar)!=flags)SHAppBarMessage(ABM_SETSTATE,&d);
}
static void secondaryBars(BOOL restore){
 HWND w=NULL;
 while((w=FindWindowEx(NULL,w,L"Shell_SecondaryTrayWnd",NULL))!=NULL){
  if(restore){
   if(RemoveProp(w,L"Aeryn100.Hidden"))ShowWindowAsync(w,SW_SHOWNOACTIVATE);
  }else if(IsWindowVisible(w)&&SetProp(w,L"Aeryn100.Hidden",(HANDLE)(UINT_PTR)1))ShowWindowAsync(w,SW_HIDE);
 }
}
static void restoreBar(UINT flags){
 secondaryBars(TRUE);
 HWND t=primaryBar();if(!t)return;
 ShowWindowAsync(t,SW_SHOWNOACTIVATE);
 putFlags(t,flags);
}
// The helper blocks on two kernel objects, with no polling or window hooks.
// It only restores on unexpected exit; normal close restores in the UI process.
static int guardMain(const char *args){
 unsigned long long p=0,f=0,r=0;unsigned int flags=0;
 if(sscanf(args,"--guard %llu %llu %llu %u",&p,&f,&r,&flags)!=4||flags>3)return 1;
 HANDLE events[2]={(HANDLE)(UINT_PTR)f,(HANDLE)(UINT_PTR)p};
 if(!GetProcessId(events[1])||WaitForSingleObject(events[0],0)!=WAIT_TIMEOUT)return 2;
 if(!SetEvent((HANDLE)(UINT_PTR)r))return 3;
 if(WaitForMultipleObjects(2,events,FALSE,INFINITE)==WAIT_OBJECT_0+1)restoreBar(flags);
 return 0;
}
static BOOL launchGuard(void){
 WCHAR file[1024],cmd[1200];DWORD n=GetModuleFileName(NULL,file,1024);
 if(!n||n>=1024)return FALSE;
 SECURITY_ATTRIBUTES sa={sizeof sa,NULL,TRUE};
 HANDLE list[3]={OpenProcess(SYNCHRONIZE|PROCESS_QUERY_LIMITED_INFORMATION,TRUE,GetCurrentProcessId()),
  CreateEvent(&sa,TRUE,FALSE,NULL),CreateEvent(&sa,TRUE,FALSE,NULL)};
 BOOL ok=FALSE,init=FALSE;
 STARTUPINFOEX si={0};si.StartupInfo.cb=sizeof si;PROCESS_INFORMATION pi={0};
 SIZE_T bytes=0;InitializeProcThreadAttributeList(NULL,1,0,&bytes);
 if(!list[0]||!list[1]||!list[2]||!bytes)goto done;
 si.lpAttributeList=HeapAlloc(GetProcessHeap(),0,bytes);
 if(!si.lpAttributeList||!(init=InitializeProcThreadAttributeList(si.lpAttributeList,1,0,&bytes)))goto done;
 if(!UpdateProcThreadAttribute(si.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,list,sizeof list,NULL,NULL))goto done;
 swprintf(cmd,1200,L"\"%ls\" --guard %llu %llu %llu %u",file,
  (unsigned long long)(UINT_PTR)list[0],(unsigned long long)(UINT_PTR)list[1],
  (unsigned long long)(UINT_PTR)list[2],savedFlags);
 if(CreateProcess(file,cmd,NULL,NULL,TRUE,EXTENDED_STARTUPINFO_PRESENT,NULL,NULL,&si.StartupInfo,&pi)){
  CloseHandle(pi.hThread);
  HANDLE wait[2]={list[2],pi.hProcess};
  if(WaitForMultipleObjects(2,wait,FALSE,3000)==WAIT_OBJECT_0 && WaitForSingleObject(pi.hProcess,0)==WAIT_TIMEOUT){
   guardProcess=pi.hProcess;finishGuard=list[1];list[1]=NULL;ok=TRUE;
  }else{SetEvent(list[1]);CloseHandle(pi.hProcess);}
 }
done:
 if(init)DeleteProcThreadAttributeList(si.lpAttributeList);
 if(si.lpAttributeList)HeapFree(GetProcessHeap(),0,si.lpAttributeList);
 for(int i=0;i<3;i++)if(list[i])CloseHandle(list[i]);
 return ok;
}
static void placeEdge(BOOL enabled);
static void leaveReplacement(void){
 if(!replacing)return;
 replacing=FALSE;showTray=FALSE;placeEdge(FALSE);observeBar(NULL);KillTimer(dock,17);
 KillTimer(dock,TRAY_TIMER);KillTimer(dock,BAR_SETTLE);KillTimer(dock,14);
 restoreBar(savedFlags);
 SetEvent(finishGuard);CloseHandle(finishGuard);CloseHandle(guardProcess);
 guardProcess=finishGuard=NULL;
}
static void syncBar(void){
 if(!replacing||showTray||asleep)return;
 if(WaitForSingleObject(guardProcess,0)!=WAIT_TIMEOUT){leaveReplacement();return;}
 HWND t=primaryBar();observeBar(t);
 if(GetSystemMetrics(SM_CMONITORS)>1)secondaryBars(FALSE);
 if(t&&IsWindowVisible(t)){
  SetWindowPos(t,NULL,0,0,0,0,SWP_ASYNCWINDOWPOS|SWP_HIDEWINDOW|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
  ShowWindowAsync(t,SW_HIDE);
 }
}
static void enterReplacement(void){
 HWND t=primaryBar();
 if(replacing)return;
 if(!t||!hotkeyOK){
  MessageBox(dock,UI(L"Taskleiste oder Notfall-Tastenkürzel nicht verfügbar. Windows bleibt unverändert.",L"Taskbar or recovery shortcut unavailable. The taskbar is unchanged."),L"Aeryn",MB_OK);return;
 }
 savedFlags=readFlags(t);
 if(!launchGuard()){
  MessageBox(dock,UI(L"Der Rückholprozess ist nicht bereit. Die Taskleiste bleibt unverändert.",L"Recovery process unavailable. The taskbar is unchanged."),L"Aeryn",MB_OK);return;
 }
 replacing=TRUE;SetTimer(dock,17,1800,NULL);
 putFlags(t,savedFlags|ABS_AUTOHIDE);
 syncBar();SetTimer(dock,BAR_SETTLE,500,NULL);
}
static void shortcut(WORD modifier,WORD key){
 INPUT keys[4]={0};
 for(int i=0;i<4;i++){
  keys[i].type=INPUT_KEYBOARD;
  keys[i].ki.wVk=(i==0||i==3)?modifier:key;
  keys[i].ki.dwFlags=(i>=2?KEYEVENTF_KEYUP:0);
  if(keys[i].ki.wVk==VK_LWIN)keys[i].ki.dwFlags|=KEYEVENTF_EXTENDEDKEY;
 }
 if(SendInput(4,keys,sizeof(INPUT))!=4)MessageBeep(MB_ICONWARNING);
}
// Only the temporary tray reveal owns these deadlines.
static ULONGLONG trayLimit,trayLeave;
static void hideTray(void){
 if(!showTray)return;
 showTray=FALSE;
 KillTimer(dock,TRAY_TIMER);KillTimer(dock,14);
 if(replacing){
  HWND t=primaryBar();
  if(t)putFlags(t,savedFlags|ABS_AUTOHIDE);
  syncBar();SetTimer(dock,BAR_SETTLE,300,NULL);
 }
 queueRefresh();
}
static void checkTray(void){
 if(!showTray)return;
 ULONGLONG now=GetTickCount64();
 HWND t=primaryBar();POINT p;RECT r;
 if(!t||now>=trayLimit){hideTray();return;}
 if(GetCursorPos(&p)&&GetWindowRect(t,&r)&&PtInRect(&r,p))
  trayLeave=now+900;
 else if(now>=trayLeave)hideTray();
}
static void systemAction(int action){
 if(action==30)shortcut(VK_CONTROL,VK_ESCAPE);
 if(action==31)shortcut(VK_LWIN,'A');
 if(action==32){
  if(!replacing){shortcut(VK_LWIN,'B');return;}
  if(showTray){hideTray();return;}
  HWND t=primaryBar();if(!t)return;
  ULONGLONG now=GetTickCount64();
  trayLimit=now+15000;trayLeave=now+3000;
  showTray=TRUE;
  if(!SetTimer(dock,TRAY_TIMER,150,NULL)){hideTray();return;}
  ShowWindowAsync(t,SW_SHOWNOACTIVATE);putFlags(t,savedFlags&~ABS_AUTOHIDE);
  SetTimer(dock,14,250,NULL);
 }
 if(action==34)shortcut(VK_LWIN,'S');
}
static void CALLBACK changed(HWINEVENTHOOK hook,DWORD event,HWND win,LONG obj,LONG child,DWORD thread,DWORD time){
 if(event==EVENT_OBJECT_LOCATIONCHANGE && (win!=watched||obj!=OBJID_WINDOW||child!=CHILDID_SELF))return;
 if(event!=EVENT_OBJECT_LOCATIONCHANGE)dirty=TRUE;
 if(win!=dock)queueRefresh();
}
// Only track geometry on the active window's UI thread.
static void watch(HWND win){
 DWORD thread=win?GetWindowThreadProcessId(win,NULL):0;
 watched=win;
 if(thread==watchedThread)return;
 if(positionHook)UnhookWinEvent(positionHook);
 positionHook=NULL;watchedThread=thread;
 if(thread)positionHook=SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE,EVENT_OBJECT_LOCATIONCHANGE,
  NULL,changed,0,thread,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
}
static void grace(UINT ms){
 if(asleep)return;
 startUntil=GetTickCount64()+ms;
 SetTimer(dock,GRACE,ms,NULL);
}
static void scheduleClock(void){
 if(asleep||full||compact)return;
 SYSTEMTIME t;GetLocalTime(&t);
 SetTimer(dock,CLOCK,60030u-1000u*t.wSecond-t.wMilliseconds,NULL);
}
static RECT grip(void){
 int left=px(barWidth/2-78),y=top?0:px(HEIGHT)-px(9);
 RECT g={left,y,px(barWidth/2+78),y+px(9)};return g;
}
static void region(void){
 RECT g=grip();
 HRGN clip=compact?CreateRoundRectRgn(g.left,g.top,g.right+1,g.bottom+1,px(9),px(9)):
  CreateRoundRectRgn(0,0,px(barWidth)+1,px(HEIGHT)+1,px(44),px(44));
 if(clip&&!SetWindowRgn(dock,clip,FALSE))DeleteObject(clip);
}
static ULONGLONG sampleTime,sampleCPU;
static UINT samplePaints,sampleChecks;
static BOOL cpu(ULONGLONG *value){
 FILETIME a,b,k,u;
 if(!GetProcessTimes(GetCurrentProcess(),&a,&b,&k,&u))return FALSE;
 *value=(((ULONGLONG)k.dwHighDateTime<<32)|k.dwLowDateTime)+
        (((ULONGLONG)u.dwHighDateTime<<32)|u.dwLowDateTime);
 return TRUE;
}
static void measure(void){
 if(asleep)return;
 if(cpu(&sampleCPU)&&SetTimer(dock,SAMPLE,30000,NULL)){
  sampleTime=GetTickCount64();samplePaints=paints;sampleChecks=checks;
 }else MessageBox(dock,UI(L"Messung nicht verfügbar.",L"Measurement unavailable."),L"Aeryn",MB_OK);
}
static void report(void){
 WCHAR text[400];ULONGLONG end,ms=GetTickCount64()-sampleTime;
 SYSTEM_INFO sys;GetSystemInfo(&sys);
 PROCESS_MEMORY_COUNTERS mem={0};mem.cb=sizeof mem;
 sampleTime=0;
 if(!cpu(&end)||!ms||!sys.dwNumberOfProcessors||!GetProcessMemoryInfo(GetCurrentProcess(),&mem,sizeof mem))return;
 double percent=(end-sampleCPU)/(100.0*ms*sys.dwNumberOfProcessors);
 swprintf(text,400,UI(L"Aeryn  ·  %.1f Sekunden\n\nCPU im Mittel      %.3f %%\nRAM am Ende     %.1f MiB\n\nZeichenvorgänge    %u\nLageprüfungen        %u\n\nCPU bezogen auf alle logischen Prozessoren.\nRAM = Arbeitssatz inkl. geteilter Seiten.\nSehr kurze CPU-Zeiten können als 0 erscheinen.",L"Aeryn  ·  %.1f seconds\n\nAverage CPU      %.3f %%\nFinal RAM           %.1f MiB\n\nRepaints              %u\nPosition checks    %u\n\nCPU is averaged across all logical processors.\nRAM includes shared working set pages.\nBrief CPU activity may round to zero."),
  ms/1000.0,percent,mem.WorkingSetSize/1048576.0,paints-samplePaints,checks-sampleChecks);
 menuOpen=1;MessageBox(dock,text,UI(L"Aeryn 1.1.2  ·  Verbrauch",L"Aeryn 1.1.2  ·  Resource usage"),MB_OK|MB_TOPMOST);menuOpen=0;
 queueRefresh();
}


#define EDGE_TIMER 16
#define BAR_CHECK 17
static BOOL edgeHold;
static void tick(void);
static BOOL alongEdge(POINT p,int width,int height,int strip,int above){
 return p.x>=0&&p.x<width&&p.y>=0&&p.y<height&&(above?p.y<strip:p.y>=height-strip);
}
#define MAX_DISPLAYS 16
static HWND sensors[MAX_DISPLAYS];
static int used;
static BOOL allowLocal;
static BOOL CALLBACK edgeForMonitor(HMONITOR monitor,HDC dc,LPRECT bounds,LPARAM arg){
 if(used>=MAX_DISPLAYS)return FALSE;
 int index=used++;
 if(!sensors[index]){
  sensors[index]=CreateWindowEx(WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_TOPMOST,
   L"AerynEdge100",L"",WS_POPUP,0,0,1,1,NULL,NULL,GetModuleHandle(NULL),NULL);
  if(sensors[index])SetLayeredWindowAttributes(sensors[index],0,1,LWA_ALPHA);
 }
 HWND w=sensors[index];if(!w)return TRUE;
 if(monitor==currentScreen&&!allowLocal){ShowWindow(w,SW_HIDE);return TRUE;}
 int strip=px(4);
 int y=top?bounds->top:bounds->bottom-strip;
 RECT old;
 if(!IsWindowVisible(w)||!GetWindowRect(w,&old)||old.left!=bounds->left||old.right!=bounds->right||old.top!=y||old.bottom!=y+strip)
  SetWindowPos(w,HWND_TOPMOST,bounds->left,y,bounds->right-bounds->left,strip,SWP_NOACTIVATE|SWP_SHOWWINDOW);
 return TRUE;
}
static void placeEdge(BOOL enabled){
 used=0;allowLocal=enabled;
 if(replacing&&!showTray&&!asleep&&(enabled||GetSystemMetrics(SM_CMONITORS)>1))
  EnumDisplayMonitors(NULL,NULL,edgeForMonitor,0);
 for(int j=used;j<MAX_DISPLAYS;j++)if(sensors[j]&&IsWindowVisible(sensors[j]))ShowWindow(sensors[j],SW_HIDE);
}
static BOOL atMonitorEdge(POINT p){
 p.x-=screenRect.left;p.y-=screenRect.top;
 return alongEdge(p,screenRect.right-screenRect.left,screenRect.bottom-screenRect.top,px(14),top);
}
static LRESULT CALLBACK edgeProc(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
 if(m==WM_MOUSEMOVE&&replacing&&!menuOpen&&!asleep&&!busy&&!showTray&&dragGroup<0){
  POINT p;if(!GetCursorPos(&p))return 0;
  HMONITOR here=MonitorFromPoint(p,MONITOR_DEFAULTTONULL);
  if(!here||here!=MonitorFromWindow(w,MONITOR_DEFAULTTONULL))return 0;
  if(here!=currentScreen){
   closePowerCard();closePreview();currentScreen=here;dirty=TRUE;
  }else if(!compact||full)return 0;
  ShowWindow(w,SW_HIDE);edgeHold=TRUE;grace(1800);SetTimer(dock,EDGE_TIMER,400,NULL);tick();return 0;
 }
 return DefWindowProc(w,m,a,b);
}
#define PREVIEW_WAIT 21
#define PREVIEW_LIFE 22
#define CARDS 5
static HWND panel;
static HTHUMBNAIL thumbs[CARDS];
static Task targets[MAXTASKS];
static int amount,page,perPage,shown,cardWidth;
static ULONGLONG lastInside;
static int closeHot=-1,closeDown=-1;
static Task closeTarget;
static RECT closeBox(int j){
 int right=(j+1)*cardWidth;
 RECT r={right-px(32),px(4),right,px(36)};
 return r;
}
static int closeAt(POINT p){
 if(previewGroup<0)return -1;
 for(int j=0;j<shown;j++){
  RECT r=closeBox(j);
  if(PtInRect(&r,p))return j;
 }
 return -1;
}
static void resetClose(void){
 closeHot=closeDown=-1;
 if(panel&&GetCapture()==panel)ReleaseCapture();
}
static void drawClose(HDC dc,int j){
 RECT r=closeBox(j);
 int x=(r.left+r.right)/2,y=(r.top+r.bottom)/2,d=px(5);
 COLORREF bg=j==closeHot?RGB(200,54,68):RGB(55,60,74);
 HGDIOBJ brush=SelectObject(dc,GetStockObject(DC_BRUSH));
 HGDIOBJ pen=SelectObject(dc,GetStockObject(NULL_PEN));
 SetDCBrushColor(dc,bg);
 RoundRect(dc,r.left,r.top,r.right,r.bottom,px(16),px(16));
 SelectObject(dc,brush);SelectObject(dc,pen);
 HPEN line=CreatePen(PS_SOLID,px(2),RGB(247,248,252));
 if(line){
  pen=SelectObject(dc,line);
  MoveToEx(dc,x-d,y-d,NULL);LineTo(dc,x+d,y+d);
  MoveToEx(dc,x-d,y+d,NULL);LineTo(dc,x+d,y-d);
  SelectObject(dc,pen);DeleteObject(line);
 }
}
static void clearThumbs(void){
 for(int i=0;i<CARDS;i++)if(thumbs[i]){DwmUnregisterThumbnail(thumbs[i]);thumbs[i]=NULL;}
}
static void closePreview(void){
 KillTimer(dock,PREVIEW_WAIT);KillTimer(dock,PREVIEW_LIFE);
 resetClose();clearThumbs();previewGroup=-1;amount=0;if(panel)ShowWindow(panel,SW_HIDE);
}
static RECT fit(int x,int y,int width,int height,int sw,int sh){
 int w=width,h=height;
 if(sw>0&&sh>0){
  if((long long)sw*height>(long long)sh*width)h=max(1,MulDiv(width,sh,sw));
  else w=max(1,MulDiv(height,sw,sh));
 }
 int l=x+(width-w)/2,t=y+(height-h)/2;
 RECT r={l,t,l+w,t+h};return r;
}
static void layoutPreview(BOOL keepPosition){
 resetClose();clearThumbs();
 shown=min(perPage,amount-page*perPage);
 int w=cardWidth*shown+px(12),h=px(amount>perPage?188:158);
 int center=box.left+px(appLeft(slotOf(previewGroup))+stepSize/2);
 int x=max(area.left,min(center-w/2,area.right-w));
 int y=top?box.bottom+px(4):box.top-h-px(4);
 // Keep the next close button beneath the pointer when the row shrinks.
 RECT old;POINT cursor;
 if(keepPosition&&GetWindowRect(panel,&old)&&GetCursorPos(&cursor)&&PtInRect(&old,cursor)){
  int oldSlot=max(0,(cursor.x-old.left-px(6))/cardWidth);
  x=max(area.left,min(old.left+max(0,oldSlot-shown+1)*cardWidth,area.right-w));
  if(h<=old.bottom-old.top)y=old.top;
 }
 SetWindowRgn(panel,CreateRoundRectRgn(0,0,w+1,h+1,px(26),px(26)),FALSE);
 SetWindowPos(panel,HWND_TOPMOST,x,y,w,h,SWP_NOACTIVATE|SWP_SHOWWINDOW);
 for(int j=0;j<shown;j++){
  HWND src=targets[page*perPage+j].win;
  if(!IsWindow(src)||FAILED(DwmRegisterThumbnail(panel,src,&thumbs[j])))continue;
  SIZE sz={0};
  DwmQueryThumbnailSourceSize(thumbs[j],&sz);
  DWM_THUMBNAIL_PROPERTIES p={0};
  p.dwFlags=DWM_TNP_VISIBLE|DWM_TNP_RECTDESTINATION|DWM_TNP_OPACITY;
  p.fVisible=TRUE;p.opacity=255;
  p.rcDestination=fit(px(12)+j*cardWidth,px(40),cardWidth-px(12),px(110),sz.cx,sz.cy);
  if(FAILED(DwmUpdateThumbnailProperties(thumbs[j],&p))){
   DwmUnregisterThumbnail(thumbs[j]);thumbs[j]=NULL;
  }
 }
 if(GetCursorPos(&cursor)&&ScreenToClient(panel,&cursor))closeHot=closeAt(cursor);
 lastInside=GetTickCount64();InvalidateRect(panel,NULL,FALSE);
}
static void turnPage(int step){
 if(amount<=perPage)return;
 int pages=(amount+perPage-1)/perPage;page=(page+step+pages)%pages;layoutPreview(FALSE);
}
static void showPreview(int group){
 if((powerCard&&IsWindowVisible(powerCard))||dragGroup>0||slotOf(group)<0||!members[group]||compact||full||asleep||menuOpen||busy)return;
 if(!panel){taskMenu(group);return;}
 closePreview();previewGroup=group;
 for(int i=0;i<count;i++)if(groupOf[i]==group)targets[amount++]=tasks[i];
 page=0;cardWidth=px(198);perPage=max(1,min(CARDS,(area.right-area.left-px(24))/cardWidth));
 layoutPreview(FALSE);SetTimer(dock,PREVIEW_LIFE,100,NULL);
}
static void previewHover(int i){
 KillTimer(dock,PREVIEW_WAIT);
 int g=groupHit(i);
 if(g==previewGroup&&g>=0)return;
 if(previewGroup>=0)closePreview();
 if(slotOf(g)>=0&&members[g]&&!compact&&panel)SetTimer(dock,PREVIEW_WAIT,330,NULL);
}
// Follow surviving windows even when another app disappears and group IDs shift.
static void syncPreview(void){
 if(previewGroup<0||busy||!amount||!perPage)return;
 int group=-1;
 for(int j=0;j<amount&&group<0;j++){
  for(int i=0;i<count;i++)if(same(targets[j],tasks[i])){group=groupOf[i];break;}
 }
 if(group<0||slotOf(group)<0){closePreview();return;}
 int n=0;
 BOOL changed=group!=previewGroup;
 for(int i=0;i<count;i++)if(groupOf[i]==group){
  if(n>=amount||!same(targets[n],tasks[i]))changed=TRUE;
  targets[n++]=tasks[i];
 }
 if(!n){closePreview();return;}
 if(!changed&&amount==n)return;
 previewGroup=group;amount=n;page=min(page,(amount-1)/perPage);
 layoutPreview(TRUE);
}
static void watchPreview(void){
 if(previewGroup<0)return;
 POINT p;RECT r;
 if(!GetCursorPos(&p)||!GetWindowRect(panel,&r)){closePreview();return;}
 // A close request can finish after the initial refresh or be cancelled.
 for(int j=0;j<shown;j++){
  HWND win=targets[page*perPage+j].win;
  if(!IsWindowVisible(win)){dirty=TRUE;queueRefresh();break;}
 }
 if(PtInRect(&r,p)||groupHit(hit(p))==previewGroup)lastInside=GetTickCount64();
 else if(GetTickCount64()-lastInside>360){closePreview();queueRefresh();}
}
static LRESULT CALLBACK panelProc(HWND w,UINT msg,WPARAM wp,LPARAM lp){
 if(msg==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
 if(msg==WM_MOUSEWHEEL){turnPage((short)HIWORD(wp)>0?-1:1);return 0;}
 POINT pt={(short)LOWORD(lp),(short)HIWORD(lp)};
 if(msg==WM_MOUSEMOVE){
  int j=closeAt(pt);
  if(j!=closeHot){
   closeHot=j;InvalidateRect(w,NULL,FALSE);
   TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,w,0};TrackMouseEvent(&track);
  }
  return 0;
 }
 if(msg==WM_MOUSELEAVE){closeHot=-1;InvalidateRect(w,NULL,FALSE);return 0;}
 if(msg==WM_CAPTURECHANGED){closeDown=-1;return 0;}
 if(msg==WM_CANCELMODE){resetClose();return 0;}
 if(msg==WM_LBUTTONDOWN&&previewGroup>=0){
  closeDown=closeAt(pt);
  if(closeDown>=0){closeTarget=targets[page*perPage+closeDown];SetCapture(w);}
  return 0;
 }
 if(msg==WM_LBUTTONUP&&previewGroup>=0){
  int j=closeAt(pt);
  if(closeDown>=0){
   BOOL match=j==closeDown&&same(closeTarget,targets[page*perPage+j]);
   Task t=closeTarget;resetClose();InvalidateRect(w,NULL,FALSE);
   if(match){
    lastInside=GetTickCount64();
    DWORD pid=0;GetWindowThreadProcessId(t.win,&pid);
    if(pid&&pid==t.pid&&IsWindowVisible(t.win)){
     HWND popup=GetLastActivePopup(t.win);
     if(!IsWindowEnabled(t.win)&&popup&&popup!=t.win)SetForegroundWindow(popup);
     else if(!PostMessage(t.win,WM_CLOSE,0,0))MessageBeep(MB_ICONWARNING);
    }
    dirty=TRUE;queueRefresh();
   }
   return 0;
  }
  if(j>=0||pt.y<0||pt.y>=px(amount>perPage?188:158))return 0;
  int x=pt.x-px(6),y=pt.y;
  if(y>=px(156)&&amount>perPage){turnPage(x<shown*cardWidth/2?-1:1);return 0;}
  if(x>=0&&x<shown*cardWidth){
   Task t=targets[page*perPage+x/cardWidth];closePreview();activateTask(t,FALSE);dirty=TRUE;queueRefresh();
  }
  return 0;
 }
 if(msg==WM_PAINT){
  PAINTSTRUCT ps;HDC dc=BeginPaint(w,&ps);RECT rc;GetClientRect(w,&rc);
  SetDCBrushColor(dc,RGB(27,30,40));FillRect(dc,&rc,GetStockObject(DC_BRUSH));
  SetBkMode(dc,TRANSPARENT);SelectObject(dc,small);SetTextColor(dc,RGB(235,238,248));
  for(int j=0;j<shown&&previewGroup>=0;j++){
   WCHAR title[192]={0};GetWindowText(targets[page*perPage+j].win,title,192);
   RECT r={px(12)+j*cardWidth,px(4),(j+1)*cardWidth-px(36),px(36)};
   DrawText(dc,title,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
   drawClose(dc,j);
   if(!thumbs[j]){
    r.top=px(40);r.bottom=px(150);r.right=(j+1)*cardWidth;
    DrawText(dc,UI(L"Vorschau nicht verfügbar",L"Preview unavailable"),-1,&r,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
   }
  }
  if(amount>perPage&&perPage>0){
   WCHAR line[100];swprintf(line,100,UI(L"‹   Zurück     %d / %d     Weiter   ›",L"‹   Back     %d / %d     Next   ›"),page+1,(amount+perPage-1)/perPage);
   rc.top=px(154);SetTextColor(dc,accent);DrawText(dc,line,-1,&rc,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
  }
  EndPaint(w,&ps);return 0;
 }
 return DefWindowProc(w,msg,wp,lp);
}
static void pauseDock(BOOL pause){
 if(asleep==pause)return;
 dirty=TRUE;
 asleep=pause;if(asleep)KillTimer(dock,STATUS_TIMER);
 if(pause){
  hideTray();
  for(int id=ANIMATE;id<=ZOOM_TIMER;id++)KillTimer(dock,id);
  closePowerCard();placeEdge(FALSE);edgeHold=FALSE;KillTimer(dock,EDGE_TIMER);closePreview();
  sampleTime=0;watch(NULL);clearMotion();tracking=FALSE;
  ShowWindow(dock,SW_HIDE);releaseCanvas();
 }else{
  full=FALSE;motionPrefs();
  SetTimer(dock,CHECK,fallback?2000:60000,NULL);
  if(!compact)scheduleClock();
  InvalidateRect(dock,NULL,FALSE);queueRefresh();
 }
}
static void power(WPARAM reason,LPARAM lp){
 if(reason==PBT_APMSUSPEND)pauseDock(TRUE);
 if(reason==PBT_APMRESUMEAUTOMATIC||reason==PBT_APMRESUMESUSPEND)pauseDock(FALSE);
 if(reason==PBT_POWERSETTINGCHANGE&&lp){
  POWERBROADCAST_SETTING *p=(POWERBROADCAST_SETTING*)lp;
  if(IsEqualGUID(&p->PowerSetting,&displayState)&&p->DataLength==sizeof(DWORD)){
   DWORD value;CopyMemory(&value,p->Data,sizeof value);pauseDock(value==0);
  }
 }
 if(!asleep){
  motionPrefs();queueRefresh();
  if(!compact&&!full)InvalidateRect(dock,NULL,FALSE);
 }
}
static void tick(void){
 if(menuOpen||asleep||busy)return;
 syncBar();
 checks++;
 POINT p;
 if(!GetCursorPos(&p))return;
 MONITORINFO info={.cbSize=sizeof(info)};
 if(!currentScreen||!GetMonitorInfo(currentScreen,&info)){
  currentScreen=MonitorFromPoint((POINT){0,0},MONITOR_DEFAULTTOPRIMARY);
  if(!GetMonitorInfo(currentScreen,&info))return;
 }
 screenRect=info.rcMonitor;
 RECT r=info.rcWork;
 if(dirty||!EqualRect(&area,&r)){
  refreshTasks(MulDiv(r.right-r.left,96,scale));
  sizeDock(MulDiv(r.right-r.left,96,scale),slots);
  syncPreview();
 }
 int w=px(barWidth),h=px(HEIGHT),x=(r.left+r.right-w)/2;
 int y=top?r.top+px(8):r.bottom-h-px(8);
 RECT next={x,y,x+w,y+h};
 if(!EqualRect(&area,&r)||!EqualRect(&box,&next)){
  area=r;box=next;
  region();
  InvalidateRect(dock,NULL,FALSE);
  SetWindowPos(dock,HWND_TOPMOST,x,y,w,h,SWP_NOACTIVATE);
 }
 HWND fg=GetForegroundWindow();
 RECT f,over;
 WCHAR cls[128]={0};
 GetClassName(fg,cls,128);
 BOOL app=fg && fg!=dock && !IsIconic(fg) && lstrcmp(cls,L"Progman") && lstrcmp(cls,L"WorkerW") && lstrcmp(cls,L"Shell_TrayWnd");
 watch(app?fg:NULL);
 BOOL valid=app && GetWindowRect(fg,&f);
 if(valid && fullscreen(fg,f)){
  placeEdge(FALSE);
  if(!full){
   closePowerCard();placeEdge(FALSE);edgeHold=FALSE;KillTimer(dock,EDGE_TIMER);closePreview();
   full=TRUE;KillTimer(dock,STATUS_TIMER);KillTimer(dock,SAMPLE);sampleTime=0;clearMotion();tracking=FALSE;
   KillTimer(dock,CLOCK);KillTimer(dock,GRACE);
   ShowWindow(dock,SW_HIDE);releaseCanvas();
  }
  return;
 }
 if(full){
  full=FALSE;statusTimer();
  if(!compact)scheduleClock();
  InvalidateRect(dock,NULL,FALSE);
 }
 // A missed button-up or capture change must not pin the dock open.
 if(dragGroup>0&&(GetCapture()!=dock||!(GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON)?VK_RBUTTON:VK_LBUTTON)&0x8000))){
  dragGroup=dragTarget=-1;
  if(GetCapture()==dock)ReleaseCapture();
 }
 if(edgeHold&&!atMonitorEdge(p)){edgeHold=FALSE;KillTimer(dock,EDGE_TIMER);grace(900);}
 BOOL covered=valid && IntersectRect(&over,&f,&box);
 BOOL atEdge=dragGroup>0||edgeHold||(!compact && PtInRect(&box,p))||previewGroup>=0||(powerCard&&IsWindowVisible(powerCard));
 BOOL show= GetTickCount64()<startUntil || atEdge || showTray || mode==1 || (mode==0 && !covered);
 if(!animOK&&fadeDir)stopFade();
 if(animOK&&!compact){
  if(!show&&fadeDir>=0){
   fadeDir=-1;
   if(!SetTimer(dock,ANIMATE,15,NULL))stopFade();
  }else if(show&&fadeDir<0)fadeDir=1;
  if(fadeDir<0)show=TRUE;
 }
 BOOL transition=compact==show;
 if(transition){
  compact=!show;
  if(show&&animOK){
   fadeStep=0;fadeDir=1;SetLayeredWindowAttributes(dock,0,opacity(0),LWA_ALPHA);
   if(!SetTimer(dock,ANIMATE,15,NULL))stopFade();
  }
  region();statusTimer();
  if(compact)KillTimer(dock,CLOCK);else scheduleClock();
 }
 int old=hover; hover=show?hit(p):-1;
 if(transition || old!=hover){
  if(hover>=0)previewHover(hover);
  advanceZoom();InvalidateRect(dock,NULL,FALSE);
 }
 placeEdge(compact&&replacing&&!showTray);
 if(!IsWindowVisible(dock))ShowWindow(dock,SW_SHOWNOACTIVATE);
}
static BOOL pressedGrip;
// One opt-in shortcut for the signed-in user, only changed from the dock menu.
enum LoginState { LOGIN_OFF, LOGIN_ON, LOGIN_OLD, LOGIN_OTHER, LOGIN_ERROR };
static const WCHAR loginMark[]=L"Aeryn | Windows-Anmeldung";
static const WCHAR loginArg[]=L"--autostart";
static enum LoginState inspectTarget(LPCWSTR exe,LPCWSTR target,LPCWSTR args,LPCWSTR label){
 if(lstrcmp(label,loginMark)||lstrcmp(args,loginArg)||!target[0])return LOGIN_OTHER;
 return !lstrcmpi(exe,target)?LOGIN_ON:LOGIN_OLD;
}
static BOOL loginPaths(WCHAR *exe,WCHAR *file){
 DWORD len=GetModuleFileNameW(NULL,exe,MAX_PATH);
 if(!len||len>=MAX_PATH||FAILED(SHGetFolderPathW(NULL,CSIDL_STARTUP,NULL,SHGFP_TYPE_CURRENT,file)))return FALSE;
 return PathAppendW(file,L"Aeryn.lnk");
}
static enum LoginState shortcutStatus(LPCWSTR exe,LPCWSTR file,BOOL legacy){
 DWORD flags=GetFileAttributesW(file);
 if(flags==INVALID_FILE_ATTRIBUTES)return GetLastError()==ERROR_FILE_NOT_FOUND?LOGIN_OFF:LOGIN_ERROR;
 if(flags&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))return LOGIN_OTHER;
 IShellLinkW *link=NULL;IPersistFile *pf=NULL;
 enum LoginState state=LOGIN_ERROR;
 if(FAILED(CoCreateInstance(&CLSID_ShellLink,NULL,CLSCTX_INPROC_SERVER,&IID_IShellLinkW,(void**)&link)))return state;
 if(SUCCEEDED(IShellLinkW_QueryInterface(link,&IID_IPersistFile,(void**)&pf))){
  WCHAR path[MAX_PATH]={0},args[512]={0},label[512]={0};
  if(SUCCEEDED(IPersistFile_Load(pf,file,STGM_READ))&&
     SUCCEEDED(IShellLinkW_GetPath(link,path,MAX_PATH,NULL,SLGP_RAWPATH))&&
     SUCCEEDED(IShellLinkW_GetArguments(link,args,512))&&
     SUCCEEDED(IShellLinkW_GetDescription(link,label,512)))
   state=legacy?(!lstrcmp(label,L"MintDock | Windows-Anmeldung")&&!lstrcmp(args,loginArg)&&
    !lstrcmpi(leaf(path),L"MintDock.exe")?LOGIN_OLD:LOGIN_OTHER):inspectTarget(exe,path,args,label);
  IPersistFile_Release(pf);
 }
 IShellLinkW_Release(link);return state;
}
static enum LoginState loginStatus(void){
 WCHAR exe[MAX_PATH],file[MAX_PATH];
 if(!loginPaths(exe,file))return LOGIN_ERROR;
 return shortcutStatus(exe,file,FALSE);
}
static BOOL oldLogin(WCHAR *file){
 WCHAR exe[MAX_PATH];
 return loginPaths(exe,file)&&PathRemoveFileSpecW(file)&&PathAppendW(file,L"MintDock.lnk")&&shortcutStatus(exe,file,TRUE)==LOGIN_OLD;
}
static BOOL writeLoginLink(LPCWSTR exe,LPCWSTR file){
 IShellLinkW *link=NULL;IPersistFile *pf=NULL;WCHAR folder[MAX_PATH];
 lstrcpynW(folder,exe,MAX_PATH);
 if(!PathRemoveFileSpecW(folder))return FALSE;
 BOOL ok=FALSE;
 if(FAILED(CoCreateInstance(&CLSID_ShellLink,NULL,CLSCTX_INPROC_SERVER,&IID_IShellLinkW,(void**)&link)))return FALSE;
 if(SUCCEEDED(IShellLinkW_SetPath(link,exe))&&SUCCEEDED(IShellLinkW_SetWorkingDirectory(link,folder))&&
    SUCCEEDED(IShellLinkW_SetArguments(link,loginArg))&&SUCCEEDED(IShellLinkW_SetDescription(link,loginMark))&&
    SUCCEEDED(IShellLinkW_QueryInterface(link,&IID_IPersistFile,(void**)&pf))){
   ok=SUCCEEDED(IPersistFile_Save(pf,file,TRUE));IPersistFile_Release(pf);
 }
 IShellLinkW_Release(link);return ok;
}
static void changeLogin(enum LoginState expected,BOOL remove){
 WCHAR exe[MAX_PATH],file[MAX_PATH];
 if(!loginPaths(exe,file)||loginStatus()!=expected||expected==LOGIN_OTHER||expected==LOGIN_ERROR){
  MessageBoxW(dock,UI(L"Der Autostart konnte nicht geprüft werden oder Aeryn.lnk gehört nicht zu diesem Schalter. Bitte den Ordner shell:startup prüfen. Es wurde nichts geändert.",L"Could not verify startup or identify Aeryn.lnk. Check shell:startup. Nothing was changed."),L"Aeryn",MB_OK|MB_ICONWARNING);return;
 }
 BOOL ok=FALSE;
 if(remove&&(expected==LOGIN_ON||expected==LOGIN_OLD))ok=DeleteFileW(file);
 else if(!remove&&(expected==LOGIN_OFF||expected==LOGIN_OLD))ok=writeLoginLink(exe,file);
 if(ok&&!remove&&loginStatus()==LOGIN_ON){
  WCHAR old[MAX_PATH];
  if(oldLogin(old)&&!DeleteFileW(old))
   MessageBoxW(dock,UI(L"Der alte MintDock-Autostart ist noch aktiv. Bitte in shell:startup prüfen.",L"MintDock still starts at sign-in. Check shell:startup."),L"Aeryn",MB_OK|MB_ICONWARNING);
 }
 if(!ok||loginStatus()!=(remove?LOGIN_OFF:LOGIN_ON))
  MessageBoxW(dock,UI(L"Bitte den Eintrag Aeryn.lnk im Ordner shell:startup prüfen. Die Änderung konnte nicht bestätigt werden.",L"Could not confirm the change. Check Aeryn.lnk in shell:startup."),L"Aeryn",MB_OK|MB_ICONWARNING);
}

static void launchGroup(int group){
 if(group<0||group>groupCount)return;
 closePreview();
 if(!group){
  WCHAR path[MAX_PATH+32];UINT n=GetWindowsDirectory(path,MAX_PATH);
  if(n&&n<MAX_PATH){lstrcat(path,L"\\explorer.exe");ShellExecute(dock,L"open",path,NULL,NULL,SW_SHOWNORMAL);}
 }else if(group<=pinCount)launchPin(group-1);
 else if(members[group]){
  LPCWSTR key=identity[first[group]];
  if(appId(key))launchPackaged(key+1);
  else if(validExe(key))ShellExecute(dock,L"open",key,NULL,NULL,SW_SHOWNORMAL);
 }
}
static void closeGroup(int group){
 if(group<0||group>groupCount)return;
 if(members[group]>1){
  WCHAR question[128];swprintf(question,128,UI(L"Alle %d Fenster dieser App schließen?",L"Close all %d windows of this app?"),members[group]);
  menuOpen=1;int answer=MessageBox(dock,question,L"Aeryn",MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION);
  menuOpen=0;if(answer!=IDYES)return;
 }
 for(int i=0;i<count;i++)if(groupOf[i]==group){
  Task t=tasks[i];DWORD pid=0;GetWindowThreadProcessId(t.win,&pid);
  if(pid&&pid==t.pid&&IsWindowVisible(t.win)&&IsWindowEnabled(t.win))PostMessage(t.win,WM_CLOSE,0,0);
 }
 dirty=TRUE;queueRefresh();
}
static BOOL pinDrop(WCHAR *path,int pos){
 WCHAR resolved[MAX_PATH]={0};
 if(!lstrcmpi(PathFindExtension(path),L".lnk")){
  IShellLinkW *link=NULL;IPersistFile *persist=NULL;
  if(FAILED(CoCreateInstance(&CLSID_ShellLink,NULL,CLSCTX_INPROC_SERVER,&IID_IShellLinkW,(void**)&link)))return FALSE;
  if(SUCCEEDED(IShellLinkW_QueryInterface(link,&IID_IPersistFile,(void**)&persist))){
   WCHAR args[1024]={0};
   if(SUCCEEDED(IPersistFile_Load(persist,path,STGM_READ))&&
      SUCCEEDED(IShellLinkW_GetArguments(link,args,1024))&&!args[0])
    IShellLinkW_GetPath(link,resolved,MAX_PATH,NULL,SLGP_RAWPATH);
   IPersistFile_Release(persist);
  }
  IShellLinkW_Release(link);path=resolved;
 }
 if(!validExe(path)||PathIsNetworkPath(path))return FALSE;
 DWORD attr=GetFileAttributes(path);
 if(attr==INVALID_FILE_ATTRIBUTES||(attr&FILE_ATTRIBUTE_DIRECTORY))return FALSE;
 if(!lstrcmpi(leaf(path),L"explorer.exe"))return TRUE;
 int index=pinFor(path);
 if(index<0){if(!addPin(path))return FALSE;index=pinCount-1;}
 movePin(index,bounded(pos,pinCount-1));return TRUE;
}
static void dropPins(HDROP drop){
 POINT point={0};DragQueryPoint(drop,&point);ClientToScreen(dock,&point);
 int group=groupHit(hit(point)),pos=group>0&&group<=pinCount?group-1:pinCount;
 closePreview();UINT files=DragQueryFile(drop,0xFFFFFFFF,NULL,0);BOOL rejected=FALSE;
 for(UINT i=0;i<files;i++){
  WCHAR file[MAX_PATH];
  if(DragQueryFile(drop,i,NULL,0)<MAX_PATH&&DragQueryFile(drop,i,file,MAX_PATH)&&pinDrop(file,pos))pos++;
  else rejected=TRUE;
 }
 DragFinish(drop);save();dirty=TRUE;queueRefresh();
 if(rejected)MessageBox(dock,UI(L"Nicht alles konnte angeheftet werden. Ziehe lokale EXE-Dateien oder einfache Verknüpfungen ohne Startargumente ins Dock. Maximal 24 Pins.",L"Some items could not be pinned. Use local EXE files or shortcuts without arguments. Limit: 24 pins."),L"Aeryn",MB_OK);
}

static void popup(void){
 closePowerCard();
 closePreview();
 HWND previous=GetForegroundWindow();
 menuOpen=1;
 HMENU m=CreatePopupMenu();
 int group=groupHit(hover);int pin=group-1;
 BOOL pinned=group>0&&group<=pinCount;
 WCHAR key[MAX_PATH]={0};
 if(group>0&&slotOf(group)>=0&&members[group])lstrcpyn(key,identity[first[group]],MAX_PATH);
 if(group>=0&&(group==0||pinned||validExe(key)||appId(key)))
  AppendMenu(m,MF_STRING,83,UI(L"Neues Fenster öffnen",L"Open new window"));
 if(slotOf(group)>=0&&members[group])
  AppendMenu(m,MF_STRING,84,members[group]>1?UI(L"Alle Fenster schließen…",L"Close all windows…"):UI(L"Fenster schließen",L"Close window"));
 if(pinned){
  AppendMenu(m,MF_STRING,61,UI(L"Vom Dock lösen",L"Unpin from dock"));
  if(pin>0)AppendMenu(m,MF_STRING,62,UI(L"Nach links",L"Move left"));
  if(pin+1<pinCount)AppendMenu(m,MF_STRING,63,UI(L"Nach rechts",L"Move right"));
  AppendMenu(m,MF_SEPARATOR,0,NULL);
 }else if(validExe(key)||appId(key)){
  AppendMenu(m,MF_STRING|(pinCount==PINS?MF_GRAYED:0),60,UI(L"Im Dock behalten",L"Keep in dock"));
  AppendMenu(m,MF_SEPARATOR,0,NULL);
 }
 if(slotOf(group)>=0&&members[group])AppendMenu(m,MF_STRING,64,UI(L"Fenster als Liste",L"List windows"));
 HMENU apps=CreatePopupMenu();
 AppendMenu(apps,MF_STRING|(pinCount==PINS?MF_GRAYED:0),20,UI(L"Programmdatei auswählen…",L"Choose an executable…"));
 AppendMenu(apps,MF_STRING,22,UI(L"ChatGPT-Desktop-App anheften",L"Pin ChatGPT Desktop"));
 AppendMenu(apps,MF_STRING,21,UI(L"Standard-Apps ergänzen",L"Add default apps"));
 if(pinCount)AppendMenu(apps,MF_SEPARATOR,0,NULL);
 for(int i=0;i<pinCount;i++){
  WCHAR text[320];swprintf(text,320,UI(L"%ls lösen",L"Unpin %ls"),names[i]);
  AppendMenu(apps,MF_STRING,100+i,text);
 }
 AppendMenu(m,MF_POPUP,(UINT_PTR)apps,UI(L"Apps anheften und lösen",L"Manage pinned apps"));
 AppendMenu(m,MF_STRING,65,UI(L"Alle Fenster",L"All windows"));
 AppendMenu(m,MF_STRING,66,UI(L"WLAN und Schnelleinstellungen",L"Wi-Fi and Quick Settings"));
 enum LoginState login=loginStatus();
 LPCWSTR title=login==LOGIN_OLD?UI(L"Autostart auf diese Version umstellen",L"Switch startup to this version"):
   login==LOGIN_OTHER?UI(L"Autostart: vorhandene Verknüpfung prüfen…",L"Startup: check existing shortcut…"):
   login==LOGIN_ERROR?UI(L"Autostart prüfen…",L"Check startup…"):UI(L"Mit Windows starten",L"Start with Windows");
 AppendMenu(m,MF_STRING|(login==LOGIN_ON?MF_CHECKED:0),80,title);
 if(login==LOGIN_OLD)AppendMenu(m,MF_STRING,81,UI(L"Bisherigen Autostart abschalten",L"Disable previous startup entry"));
 AppendMenu(m,MF_STRING|(glass?MF_CHECKED:0),7,UI(L"Glasoptik",L"Glass effect"));
 AppendMenu(m,MF_STRING|(replacing?MF_CHECKED:0),25,UI(L"Windows-Taskleiste ersetzen (diese Sitzung)",L"Replace Windows taskbar for this session"));
 HMENU widths=CreatePopupMenu();
 AppendMenu(widths,MF_STRING,70,UI(L"Kompakt",L"Compact"));
 AppendMenu(widths,MF_STRING,71,UI(L"Lang",L"Wide"));
 AppendMenu(widths,MF_STRING,72,UI(L"Extra lang",L"Extra wide"));
 CheckMenuRadioItem(widths,70,72,70+spacing,MF_BYCOMMAND);
 AppendMenu(m,MF_POPUP,(UINT_PTR)widths,UI(L"Dock-Breite",L"Dock width"));
 HMENU settings=CreatePopupMenu();
 AppendMenu(settings,MF_STRING,34,UI(L"Windows-Suche",L"Windows Search"));
 AppendMenu(settings,MF_STRING,35,UI(L"WLAN-Einstellungen",L"Wi-Fi settings"));
 AppendMenu(settings,MF_STRING,36,UI(L"Bluetooth-Einstellungen",L"Bluetooth settings"));
 AppendMenu(settings,MF_STRING,37,UI(L"Sound-Einstellungen",L"Sound settings"));
 AppendMenu(settings,MF_STRING,38,UI(L"Systemsteuerung",L"Control Panel"));
 AppendMenu(settings,MF_STRING,8,UI(L"Windows-Taskleisteneinstellungen…",L"Taskbar settings…"));
 AppendMenu(m,MF_POPUP,(UINT_PTR)settings,UI(L"Windows-Einstellungen",L"Windows settings"));
 HMENU langs=CreatePopupMenu();
 AppendMenu(langs,MF_STRING,85,L"Deutsch");
 AppendMenu(langs,MF_STRING,86,L"English");
 CheckMenuRadioItem(langs,85,86,english?86:85,MF_BYCOMMAND);
 AppendMenu(m,MF_POPUP,(UINT_PTR)langs,L"Sprache / Language");
 AppendMenu(m,MF_SEPARATOR,0,NULL);
 AppendMenu(m,MF_STRING,1,UI(L"Bei Überlappung ausblenden",L"Hide on overlap"));
 AppendMenu(m,MF_STRING,2,UI(L"Immer sichtbar",L"Always visible"));
 AppendMenu(m,MF_STRING,3,UI(L"Nur bei Maus am Rand",L"Show at screen edge only"));
 CheckMenuRadioItem(m,1,3,mode+1,MF_BYCOMMAND);
 AppendMenu(m,MF_STRING,4,top?UI(L"Nach unten",L"Move to bottom"):UI(L"Nach oben",L"Move to top"));
 AppendMenu(m,MF_STRING,5,UI(L"Mint / Violett wechseln",L"Switch between mint and violet"));
 AppendMenu(m,MF_SEPARATOR,0,NULL);
 AppendMenu(m,MF_STRING|(sampleTime?MF_GRAYED:0),9,sampleTime?UI(L"Messung läuft…",L"Measuring…"):UI(L"Verbrauch messen (30 s)",L"Measure resource usage (30 s)"));
 AppendMenu(m,MF_STRING,6,UI(L"Aeryn beenden",L"Quit Aeryn"));
 POINT p; GetCursorPos(&p);
 SetForegroundWindow(dock);
 int id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,dock,NULL);
 DestroyMenu(m);menuOpen=0;
 if(GetForegroundWindow()==dock && previous && previous!=dock)SetForegroundWindow(previous);
 if(id==83)launchGroup(group);
 if(id==85||id==86)english=id==86;
 if(id==84)closeGroup(group);
 if(id==80||id==81)changeLogin(login,id==81||login==LOGIN_ON);
 if(id==25){KillTimer(dock,LOGIN_READY);if(replacing)leaveReplacement();else enterReplacement();}
 if(id>=70&&id<=72)spacing=id-70;
 if(id==34)systemAction(34);
 if(id>=35&&id<=37){
  const WCHAR *uris[]={L"ms-settings:network-wifi",L"ms-settings:bluetooth",L"ms-settings:sound"};
  ShellExecute(dock,L"open",uris[id-35],NULL,NULL,SW_SHOWNORMAL);
 }
 if(id==38){
  WCHAR file[MAX_PATH+20];UINT n=GetSystemDirectory(file,MAX_PATH);
  if(n&&n<MAX_PATH){lstrcat(file,L"\\control.exe");ShellExecute(dock,L"open",file,NULL,NULL,SW_SHOWNORMAL);}
 }
 if(id==9)measure();
 if(id>=1&&id<=3)mode=id-1;
 if(id==4)top=!top;
 if(id==5)accent=accent==RGB(129,246,207)?RGB(199,166,255):RGB(129,246,207);
 if(id==6){DestroyWindow(dock);return;}
 if(id==7){glass=!glass;SetLayeredWindowAttributes(dock,0,opacity(8),LWA_ALPHA);}
 if(id==8)ShellExecute(dock,L"open",L"ms-settings:taskbar",NULL,NULL,SW_SHOWNORMAL);
 if(id==20)choose();
 if(id==21)defaults();
 if(id==22)pinChat();
 if(id==60)addPin(key);
 if(id==61)removePin(pin);
 if(id==62)swapPins(pin,pin-1);
 if(id==63)swapPins(pin,pin+1);
 if(id==64)taskMenu(group);
 if(id==65)taskMenu(-1);
 if(id==66)systemAction(31);
 if(id>=100&&id<100+PINS)removePin(id-100);
 if(id&&id!=80&&id!=81){save();dirty=TRUE;}
 grace(1500);
 InvalidateRect(dock,NULL,FALSE);tick();
}
static void drawText(HDC d,HFONT font,COLORREF c,LPCWSTR t,int x,int y,int w,int h){
 SelectObject(d,font);SetTextColor(d,c);
 RECT r={px(x),px(y),px(x+w),px(y+h)};
 DrawText(d,t,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
}
static void closePowerCard(void){
 if(!powerCard||!IsWindowVisible(powerCard))return;
 KillTimer(powerCard,1);ShowWindow(powerCard,SW_HIDE);queueRefresh();
}
static BOOL supplement(SYSTEM_POWER_STATUS *b,const SYSTEM_BATTERY_STATE *s){
 if(b->BatteryLifeTime!=0xffffffffu||b->ACLineStatus!=0||!s->BatteryPresent||
    s->AcOnLine||s->Charging||!s->Discharging)return FALSE;
 if(s->EstimatedTime!=0xffffffffu&&s->EstimatedTime>0){
  b->BatteryLifeTime=s->EstimatedTime;return FALSE;
 }
 // Reject sentinel values and implausible laptop telemetry.
 LONG rate=(LONG)s->Rate;
 if(rate>-100||rate< -500000||s->RemainingCapacity==0||s->RemainingCapacity>250000||
    !s->MaxCapacity||s->MaxCapacity>250000||s->RemainingCapacity>s->MaxCapacity)return FALSE;
 unsigned long long sec=3600ULL*s->RemainingCapacity/(unsigned long long)(-rate);
 if(sec>7ULL*86400)return FALSE;
 b->BatteryLifeTime=(DWORD)sec;return TRUE;
}
static void powerText(const SYSTEM_POWER_STATUS *b,BOOL ok,WCHAR *head,WCHAR *detail){
 if(!ok){wcscpy(head,UI(L"Status unbekannt",L"Status unknown"));wcscpy(detail,UI(L"Windows liefert keine Akkudaten.",L"No battery data from Windows."));return;}
 if(b->BatteryFlag!=255&&(b->BatteryFlag&128)){
  wcscpy(head,UI(L"Kein Akku",L"No battery"));wcscpy(detail,UI(L"Kein Systemakku erkannt.",L"No system battery detected."));return;
 }
 BOOL charging=b->BatteryFlag!=255&&(b->BatteryFlag&8);
 if(b->ACLineStatus==1||charging){
  wcscpy(head,b->BatteryLifePercent==100?UI(L"Voll geladen",L"Fully charged"):charging?UI(L"Akku lädt",L"Charging"):UI(L"Netzbetrieb",L"Plugged in"));
  wcscpy(detail,UI(L"Restlaufzeit nur im Akkubetrieb.",L"Unplug to see time remaining."));return;
 }
 DWORD seconds=b->BatteryLifeTime;
 if(seconds==0xffffffffu){
  wcscpy(head,UI(L"Keine Schätzung",L"No estimate"));wcscpy(detail,UI(L"Windows meldet keine Restzeit.",L"Windows has no runtime estimate."));return;
 }
 if(seconds<60)wcscpy(head,UI(L"Unter 1 Min.",L"Under 1 min"));
 else swprintf(head,80,UI(L"%lu Std. %02lu Min.",L"%lu h %02lu min"),(unsigned long)(seconds/3600),(unsigned long)(seconds/60%60));
 wcscpy(detail,UI(L"Geschätzte Restlaufzeit laut Windows",L"Time remaining according to Windows"));
}
static LRESULT CALLBACK powerProc(HWND w,UINT m,WPARAM a,LPARAM b){
 if(m==WM_ACTIVATE&&LOWORD(a)==WA_INACTIVE){closePowerCard();return 0;}
 if((m==WM_KEYDOWN&&a==VK_ESCAPE)||m==WM_CLOSE){closePowerCard();return 0;}
 if(m==WM_TIMER){InvalidateRect(w,NULL,FALSE);return 0;}
 if(m==WM_LBUTTONUP){
  closePowerCard();
  if(HIWORD(b)>=px(115))ShellExecute(dock,L"open",L"ms-settings:batterysaver",NULL,NULL,SW_SHOWNORMAL);
  return 0;
 }
 if(m==WM_PAINT){
  PAINTSTRUCT ps;HDC dc=BeginPaint(w,&ps);RECT rc;GetClientRect(w,&rc);
  SYSTEM_POWER_STATUS bat={0};BOOL ok=GetSystemPowerStatus(&bat);
  WCHAR head[80],detail[96],pct[24]=L"–";
  BOOL local=FALSE;
  if(ok&&bat.ACLineStatus==0&&bat.BatteryLifeTime==0xffffffffu&&
     (bat.BatteryFlag==255||!(bat.BatteryFlag&(128|8)))){
   SYSTEM_BATTERY_STATE state={0};
   if(CallNtPowerInformation(SystemBatteryState,NULL,0,&state,sizeof state)==0)local=supplement(&bat,&state);
  }
  powerText(&bat,ok,head,detail);
  if(local)wcscpy(detail,UI(L"Schätzung bei aktuellem Verbrauch",L"Estimate based on current usage"));
  BOOL known=ok&&bat.BatteryLifePercent<=100&&!(bat.BatteryFlag!=255&&(bat.BatteryFlag&128));
  if(known)swprintf(pct,24,L"%d %%",bat.BatteryLifePercent);
  SetBkMode(dc,TRANSPARENT);SetDCBrushColor(dc,RGB(26,29,38));FillRect(dc,&rc,GetStockObject(DC_BRUSH));
  drawText(dc,small,RGB(212,218,232),UI(L"AKKU",L"BATTERY"),12,8,72,26);
  drawText(dc,normal,accent,pct,215,8,72,26);
  RECT bar={px(20),px(39),px(276),px(44)};
  SetDCBrushColor(dc,RGB(61,67,79));FillRect(dc,&bar,GetStockObject(DC_BRUSH));
  if(known){
   bar.right=bar.left+MulDiv(bar.right-bar.left,bat.BatteryLifePercent,100);
   SetDCBrushColor(dc,bat.BatteryLifePercent<20?RGB(255,176,106):accent);FillRect(dc,&bar,GetStockObject(DC_BRUSH));
  }
  drawText(dc,powerFont,RGB(246,248,255),head,4,51,288,34);
  drawText(dc,small,RGB(198,206,221),detail,4,84,288,21);
  RECT footer={0,px(115),rc.right,rc.bottom};
  SetDCBrushColor(dc,RGB(38,42,54));FillRect(dc,&footer,GetStockObject(DC_BRUSH));
  drawText(dc,small,accent,UI(L"Energieeinstellungen öffnen  ›",L"Open power settings  ›"),0,115,296,34);
  EndPaint(w,&ps);return 0;
 }
 return DefWindowProc(w,m,a,b);
}
static void togglePowerCard(void){
 closePreview();
 if(!powerCard)return;
 if(IsWindowVisible(powerCard)){closePowerCard();return;}
 int w=px(296),h=px(149),x=box.right-px(STATUS_WIDTH-57)-w/2;
 int y=top?box.bottom+px(8):box.top-h-px(8);
 x=max(area.left,min(x,area.right-w));y=max(area.top,min(y,area.bottom-h));
 HRGN shape=CreateRoundRectRgn(0,0,w+1,h+1,px(28),px(28));
 if(shape&&!SetWindowRgn(powerCard,shape,FALSE))DeleteObject(shape);
 SetWindowPos(powerCard,HWND_TOPMOST,x,y,w,h,SWP_SHOWWINDOW);
 SetForegroundWindow(powerCard);SetFocus(powerCard);InvalidateRect(powerCard,NULL,FALSE);
 SetTimer(powerCard,1,15000,NULL);
}

static void paint(void){
 PAINTSTRUCT ps;HDC out=BeginPaint(dock,&ps);
 paints++;
 if(compact){
  RECT g=grip();SetDCBrushColor(out,accent);
  FillRect(out,&g,GetStockObject(DC_BRUSH));EndPaint(dock,&ps);return;
 }
 HDC d=buffer(out);if(!d){EndPaint(dock,&ps);return;}
 int w=px(barWidth),h=px(HEIGHT);
 SetViewportOrgEx(d,0,0,NULL);
 SetBkMode(d,TRANSPARENT);
 SelectObject(d,GetStockObject(DC_BRUSH));SelectObject(d,GetStockObject(DC_PEN));
 SetDCPenColor(d,RGB(72,76,90));SetDCBrushColor(d,RGB(23,25,34));
 RoundRect(d,0,0,w,h,px(44),px(44));
 if(glass){
  // Two-tone inset rim and a subtle tinted gradient, no live desktop sampling.
  TRIVERTEX gradient[2]={{0,0,0x3030,0x3440,0x4650,0},{w,h,0x1110,0x1310,0x2010,0}};
  GRADIENT_RECT span={0,1};
  GradientFill(d,gradient,2,&span,1,GRADIENT_FILL_RECT_V);
  SelectObject(d,GetStockObject(NULL_BRUSH));
  SetDCPenColor(d,RGB(104,110,132));RoundRect(d,0,0,w,h,px(44),px(44));
  SetDCPenColor(d,RGB(53,58,75));RoundRect(d,1,1,w-1,h-1,px(43),px(43));
  SelectObject(d,GetStockObject(DC_BRUSH));
 }
 int end=barWidth-STATUS_WIDTH;
 BOOL mint=accent==RGB(129,246,207);
 COLORREF edge=mint?RGB(71,120,117):RGB(109,91,151);
 COLORREF tint=mint?RGB(38,72,74):RGB(59,48,88);
 SetDCPenColor(d,RGB(59,65,83));SetDCBrushColor(d,RGB(24,27,40));
 RoundRect(d,px(end+34),px(4),px(end+166),px(44),px(28),px(28));
 SetDCPenColor(d,hover==30?accent:edge);SetDCBrushColor(d,tint);
 Ellipse(d,px(5),px(7),px(39),px(41));
 drawText(d,icons,hover==30?accent:RGB(231,236,249),L"\uE782",2,0,44,HEIGHT);
 for(int slot=0;slot<=slots;slot++){
  int g=groupAt(slot);
  int x=appLeft(slot),z=slot==slotHit(hover)?magnify[slot]:0,center=x+stepSize/2;
  BOOL current=FALSE;
  if(members[g])for(int k=0;k<count;k++)if(groupOf[k]==g&&tasks[k].win==active){current=TRUE;break;}
  if(z){
   SetDCPenColor(d,accent);SetDCBrushColor(d,mint?RGB(48,88,86):RGB(79,65,110));
   int radius=min(stepSize/2-1,18+z);
   RoundRect(d,px(center-radius),px(3),px(center+radius),px(39),px(18),px(18));
  }
  if(dragTarget==g&&dragGroup!=g){
   SetDCPenColor(d,accent);SetDCBrushColor(d,accent);
   int marker=x+(g>dragGroup?stepSize-2:0);
   RoundRect(d,px(marker),px(12),px(marker+3),px(40),px(3),px(3));
  }
  HICON image=g==0?folderIcon:(g<=pinCount?pics[g-1]:NULL);
  if(!image&&members[g])image=tasks[first[g]].icon;
  if(image)DrawIconEx(d,px(center-13-z),px(9-2*z),image,px(26+2*z),px(26+2*z),0,NULL,DI_NORMAL);
  else if(g>0&&g<=pinCount&&(pendingChat(paths[g-1])||nativeChat(paths[g-1]))){
   SetDCBrushColor(d,RGB(220,246,239));SetDCPenColor(d,RGB(220,246,239));
   RoundRect(d,px(center-14-z),px(8-z),px(center+14+z),px(36+z),px(14),px(14));
   drawText(d,small,RGB(22,40,41),L"GPT",x,0,stepSize,44);
  }
  else drawText(d,icons,accent,g?L"\uECAA":L"\uE8B7",x,0,stepSize,44);
  if(members[g]){
   COLORREF col=current?accent:RGB(192,197,208);
   SetDCPenColor(d,col);SetDCBrushColor(d,col);
   int delta=current?8:2;
   RoundRect(d,px(center-delta),px(40),px(center+delta),px(44),px(4),px(4));
  }
  if(members[g]>1){
   WCHAR number[12];swprintf(number,12,L"%d",members[g]);
   int left=members[g]>9?-5:4;
   SetDCBrushColor(d,accent);SetDCPenColor(d,accent);
   RoundRect(d,px(center+left),px(1),px(center+21),px(16),px(16),px(16));
   drawText(d,small,RGB(22,28,36),number,center+left,1,21-left,15);
  }
 }
 int firstRunning=slotOf(pinCount+1);
 if(firstRunning>0&&(!arrow||firstRunning!=hold+1)){
  int sep=appLeft(firstRunning);
  SetDCPenColor(d,RGB(83,90,108));MoveToEx(d,px(sep),px(11),NULL);LineTo(d,px(sep),px(37));
 }
 if(arrow){
  COLORREF muted=RGB(103,108,125),regular=RGB(224,231,244);
  drawText(d,normal,!offset?muted:hover==40?accent:regular,L"‹",appLeft(hold+1)-arrow,0,arrow,HEIGHT);
  drawText(d,normal,offset==scrollMax?muted:hover==41?accent:regular,L"›",end-arrow,0,arrow,HEIGHT);
  int left=appLeft(hold+1),span=end-arrow-left;
  int length=max(16,span*(slots-hold)/(groupCount-hold));
  int marker=left+MulDiv(span-length,offset,scrollMax);
  SetDCPenColor(d,accent);SetDCBrushColor(d,accent);
  RoundRect(d,px(marker),px(HEIGHT-3),px(marker+length),px(HEIGHT-1),px(2),px(2));
 }
 drawText(d,normal,hover==5?accent:RGB(206,211,222),L"···",end,0,34,HEIGHT);
 drawText(d,icons,hover==32?accent:RGB(212,218,230),L"\uE70E",end+166,0,34,HEIGHT);
 SYSTEM_POWER_STATUS b;WCHAR pct[16]=L"–";
 BOOL known=GetSystemPowerStatus(&b)&&b.BatteryLifePercent<=100;
 if(known)swprintf(pct,16,L"%d%%",b.BatteryLifePercent);
 int x=end+45;
 COLORREF tone=known&&b.BatteryLifePercent<20?RGB(255,172,111):accent;
 SetDCPenColor(d,RGB(182,194,208));SetDCBrushColor(d,RGB(40,47,57));
 RoundRect(d,px(x),px(9),px(x+22),px(20),px(5),px(5));
 SetDCPenColor(d,tone);SetDCBrushColor(d,tone);
 if(known&&b.BatteryLifePercent)Rectangle(d,px(x+2),px(11),px(x+2+max(1,18*b.BatteryLifePercent/100)),px(18));
 Rectangle(d,px(x+23),px(12),px(x+25),px(17));
 drawText(d,small,RGB(219,223,234),pct,end+34,21,46,18);
 SYSTEMTIME now;GetLocalTime(&now);WCHAR clock[16],date[32];
 swprintf(clock,16,L"%02d:%02d",now.wHour,now.wMinute);
 swprintf(date,32,L"%02d.%02d.%04d",now.wDay,now.wMonth,now.wYear);
 drawText(d,normal,hover==4?accent:RGB(246,248,255),clock,end+80,3,86,23);
 drawText(d,small,RGB(184,193,211),date,end+80,24,86,18);
 drawText(d,icons,hover==31?accent:RGB(236,238,246),networkGlyph,end+200,0,36,HEIGHT);
 if(networkGlyph[0]==0xE774){
  SetDCPenColor(d,RGB(254,156,145));MoveToEx(d,px(end+210),px(32),NULL);LineTo(d,px(end+226),px(16));
 }
 WCHAR speaker[12]={level<0?0xE767:muted?0xE74F:level==0?0xE992:level<34?0xE993:level<67?0xE994:0xE995,0};
 if(volumeTip&&!muted&&level>=0)swprintf(speaker,12,L"%d%%",level);
 drawText(d,volumeTip&&!muted?small:icons,hover==3?accent:RGB(236,238,246),speaker,end+236,0,44,HEIGHT);
 BitBlt(out,0,0,w,h,d,0,0,SRCCOPY);
 EndPaint(dock,&ps);
}
static void scrollDock(int amount){
 if(!scrollMax||compact||dragGroup>0||menuOpen||busy||!amount)return;
 closePreview();
 if(!slide(amount))return;
 busy=TRUE;visibleIcons();busy=FALSE;
 POINT p;
 if(GetCursorPos(&p))hover=hit(p);
 grace(950);advanceZoom();
 if(groupHit(hover)>=0)previewHover(hover);
 InvalidateRect(dock,NULL,FALSE);
}
static void resetFonts(int dpi);
static int loginTries;
static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
 if(shellEvent&&msg==shellEvent){
  if(wp==HSHELL_WINDOWCREATED||wp==HSHELL_WINDOWDESTROYED||wp==HSHELL_WINDOWACTIVATED){
   dirty=TRUE;queueRefresh();
  }
  return 0;
 }
 switch(msg){
 case WM_HOTKEY:
  if(wp==BAR_HOTKEY){
   KillTimer(hwnd,LOGIN_READY);
   leaveReplacement();grace(4000);queueRefresh();
  }
  return 0;
 case WM_ENDSESSION:if(wp)leaveReplacement();break;
 case WM_TIMER:
  if(wp==ANIMATE){
   if(!fadeDir)return 0;
   fadeStep=bounded(fadeStep+fadeDir,8);
   if(fadeStep==0){
    compact=TRUE;hover=-1;tracking=FALSE;region();statusTimer();
    KillTimer(dock,CLOCK);clearMotion();InvalidateRect(dock,NULL,FALSE);
    placeEdge(replacing&&!showTray);queueRefresh();
   }else if(fadeStep==8)stopFade();
   else SetLayeredWindowAttributes(dock,0,opacity(fadeStep),LWA_ALPHA);
   return 0;
  }
  if(wp==STATUS_TIMER){statusUpdate();return 0;}
  if(wp==VOLUME_TIP){KillTimer(hwnd,VOLUME_TIP);volumeTip=FALSE;InvalidateRect(hwnd,NULL,FALSE);return 0;}
  if(wp==LOGIN_READY){
   if(primaryBar()&&GetShellWindow()){
    KillTimer(hwnd,LOGIN_READY);enterReplacement();dirty=TRUE;queueRefresh();
   }else if(++loginTries>=30)KillTimer(hwnd,LOGIN_READY);
   return 0;
  }
  if(wp==PREVIEW_WAIT){KillTimer(hwnd,PREVIEW_WAIT);showPreview(groupHit(hover));return 0;}
  if(wp==PREVIEW_LIFE){watchPreview();return 0;}
  if(wp==BAR_CHECK){
   if(!asleep&&replacing){
    if(showTray)checkTray();
    else if(!compact&&!full&&mode!=1&&!busy&&!menuOpen)tick();
    else syncBar();
   }
   return 0;
  }
  if(wp==EDGE_TIMER){
   POINT p;
   if(!GetCursorPos(&p)||!atMonitorEdge(p)){
    KillTimer(hwnd,EDGE_TIMER);edgeHold=FALSE;grace(900);tick();
   }
   return 0;
  }
  if(wp==14){KillTimer(hwnd,14);if(showTray&&!asleep)shortcut(VK_LWIN,'B');return 0;}
  if(wp==TRAY_TIMER){checkTray();return 0;}
  if(wp==BAR_SETTLE){KillTimer(hwnd,BAR_SETTLE);syncBar();}
  if(asleep)return 0;
  if(wp==ZOOM_TIMER){advanceZoom();return 0;}
  if(wp==CHECK)dirty=TRUE;
  if(wp==SAMPLE){KillTimer(hwnd,SAMPLE);if(sampleTime)report();return 0;}
  if(wp==CLOCK){
   KillTimer(hwnd,CLOCK);
   if(!compact&&!full){scheduleClock();InvalidateRect(hwnd,NULL,FALSE);}
   return 0;
  }
  if(wp==GRACE||wp==REFRESH)KillTimer(hwnd,wp);


  tick();return 0;
 case WM_DPICHANGED:
  if(ready&&LOWORD(wp)){
   closePreview();
   closePowerCard();
   resetFonts(LOWORD(wp));SetRectEmpty(&area);queueRefresh();
  }
  return 0;
 case WM_DISPLAYCHANGE:case WM_SETTINGCHANGE:
  if(ready&&!asleep){
   if(msg==WM_DISPLAYCHANGE)closePowerCard();
   if(msg==WM_DISPLAYCHANGE){releaseCanvas();closePreview();dirty=TRUE;SetRectEmpty(&area);}
   motionPrefs();queueRefresh();InvalidateRect(hwnd,NULL,FALSE);
  }
  break;
 case WM_POWERBROADCAST:
  if(ready)power(wp,lp);
  if(powerCard&&IsWindowVisible(powerCard))InvalidateRect(powerCard,NULL,FALSE);
  return TRUE;
 case WM_TIMECHANGE:
  if(dock&&!asleep&&!full&&!compact){scheduleClock();InvalidateRect(hwnd,NULL,FALSE);}
  queueRefresh();break;
 case WM_CAPTURECHANGED:
  dragGroup=dragTarget=-1;queueRefresh();InvalidateRect(hwnd,NULL,FALSE);return 0;
 case WM_MOUSEWHEEL:case WM_MOUSEHWHEEL:{
  POINT mouse={(short)LOWORD(lp),(short)HIWORD(lp)};
  if(!compact&&hit(mouse)==3){
   if(msg==WM_MOUSEWHEEL){
    int amount=(short)HIWORD(wp);
    if((amount>0)!=(volumeRemainder>0))volumeRemainder=0;
    volumeRemainder+=amount;
    int steps=volumeRemainder/120;volumeRemainder%=120;
    if(steps)audioState(steps,FALSE);
   }
   return 0;
  }
  if(!scrollMax||compact)break;
  int delta=(short)HIWORD(wp);
  int steps=gestureSteps(msg==WM_MOUSEHWHEEL,delta,GetTickCount64());
  scrollDock(steps);return 0;}
 case WM_MOUSEMOVE:{
  if(dragGroup>0&&GetCapture()==hwnd){
   POINT p;GetCursorPos(&p);
   if(abs(p.x-dragStart.x)>=px(7)||dragTarget>0){
    int g=groupHit(hit(p));
    dragTarget=g>0&&g<=pinCount?g:dragGroup;
    InvalidateRect(hwnd,NULL,FALSE);
   }
   return 0;
  }
  if(!tracking){TRACKMOUSEEVENT track={sizeof track,TME_LEAVE,hwnd,0};tracking=TrackMouseEvent(&track);}
  if(compact){grace(850);tick();}
  else{
   POINT p;GetCursorPos(&p);int i=hit(p);
   if(i!=hover){hover=i;previewHover(i);advanceZoom();}
  }
  return 0;}
 case WM_MOUSELEAVE:
  volumeRemainder=0;wheelAxis=-1;partial=0;tracking=FALSE;hover=-1;KillTimer(hwnd,PREVIEW_WAIT);
  if(asleep||full)return 0;
  advanceZoom();
  if(!compact){InvalidateRect(hwnd,NULL,FALSE);queueRefresh();}
  return 0;
 case WM_PAINT:if(!dock||asleep||full)break;paint();return 0;
 case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
 case WM_DROPFILES:dropPins((HDROP)wp);return 0;
 case WM_MBUTTONUP:{
  POINT p;if(!compact&&GetCursorPos(&p)){
   int i=hit(p);
   if(i==3)audioState(0,TRUE);else launchGroup(groupHit(i));
  }
  return 0;}
 case WM_RBUTTONUP:{
  POINT cursor;
  if(!compact&&GetCursorPos(&cursor)&&hit(cursor)==31){
   closePreview();closePowerCard();
   ShellExecute(hwnd,L"open",L"ms-settings:network-status",NULL,NULL,SW_SHOWNORMAL);
  }else{if(GetCursorPos(&cursor))hover=hit(cursor);popup();}
  return 0;}
 case WM_LBUTTONDOWN:{
  pressedGrip=compact;POINT p;GetCursorPos(&p);int g=groupHit(hit(p));
  if(hit(p)!=2)closePowerCard();
  if(!compact&&g>0&&g<=pinCount){
   closePreview();dragStart=p;dragGroup=g;dragTarget=-1;SetCapture(hwnd);
   if(GetCapture()!=hwnd)dragGroup=-1;
  }
  pressed=(slotOf(g)>=0&&members[g])?tasks[first[g]].win:NULL;return 0;}
 case WM_LBUTTONUP:{
  if(dragGroup>0){
   int from=dragGroup,to=dragTarget;
   dragGroup=dragTarget=-1;
   if(GetCapture()==hwnd)ReleaseCapture();
   queueRefresh();
   if(to>0){
    movePin(from-1,to-1);save();dirty=TRUE;tick();return 0;
   }
  }
  if(pressedGrip||compact){pressedGrip=FALSE;grace(850);tick();return 0;}
  POINT p;GetCursorPos(&p);int i=hit(p),g=groupHit(i);
  closePreview();
  if(slotOf(g)>=0){
   if(members[g]&&pressed!=tasks[first[g]].win)return 0;
   if(!members[g]||(GetKeyState(VK_SHIFT)&0x8000)){
    launchGroup(g);
   }else if(members[g]>1)showPreview(g);
   else taskMenu(g);
  }else if(i==40||i==41){partial=0;scrollDock(i==40?-1:1);}
  else if(i==4)shortcut(VK_LWIN,'N');
  else if(i==2)togglePowerCard();
  else if(i==3)ShellExecute(hwnd,L"open",L"ms-settings:apps-volume",NULL,NULL,SW_SHOWNORMAL);
  else if(i==30||i==31||i==32)systemAction(i);
  else if(i==5)taskMenu(-1);
  return 0;}
 case WM_DESTROY:
  closePreview();if(panel&&IsWindow(panel))DestroyWindow(panel);
  leaveReplacement();
  for(int j=0;j<MAX_DISPLAYS;j++)if(sensors[j])DestroyWindow(sensors[j]);
  if(hotkeyOK)UnregisterHotKey(hwnd,BAR_HOTKEY);
  ready=FALSE;
  if(shellEvent)DeregisterShellHookWindow(hwnd);
  for(int i=0;i<count;i++)if(tasks[i].icon)DestroyIcon(tasks[i].icon);
  if(displayNotice)UnregisterPowerSettingNotification(displayNotice);
  releaseCanvas();
  watch(NULL);
  for(int i=0;i<3;i++)if(hooks[i])UnhookWinEvent(hooks[i]);
  dock=NULL;PostQuitMessage(0);return 0;
 }
 return DefWindowProc(hwnd,msg,wp,lp);
}
static HFONT font(int size,int weight,LPCWSTR face){
 return CreateFont(-px(size),0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,face);
}
static void dropFonts(void){
 releaseCanvas();

 if(icons)DeleteObject(icons);
 if(normal)DeleteObject(normal);
 if(small)DeleteObject(small);
 if(powerFont)DeleteObject(powerFont);
}
static void resetFonts(int dpi){
 dropFonts();scale=dpi;
 powerFont=font(22,600,L"Segoe UI");icons=font(18,400,L"Segoe MDL2 Assets");normal=font(16,600,L"Segoe UI");small=font(12,400,L"Segoe UI");

}
int WINAPI WinMain(HINSTANCE inst,HINSTANCE prev,LPSTR args,int show){
 english=PRIMARYLANGID(GetUserDefaultUILanguage())!=LANG_GERMAN;
 if(!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2))SetProcessDPIAware();
 if(!strncmp(args,"--guard ",8))return guardMain(args);
 if(!strcmp(args,"--restore")){
  HWND existing=FindWindow(L"Aeryn100",NULL);
  if(existing)PostMessage(existing,WM_CLOSE,0,0);
  else restoreBar(ABS_ALWAYSONTOP);
  return 0;
 }
 BOOL fromLogin=!lstrcmpiA(args,"--autostart");
 HANDLE lock=CreateMutex(NULL,FALSE,L"Local\\MintDock01");
 if(!lock||GetLastError()==ERROR_ALREADY_EXISTS){
  if(fromLogin)return 0;
  MessageBox(NULL,UI(L"Aeryn oder MintDock läuft bereits. Bitte zuerst die laufende Version per Rechtsklick beenden.",L"Aeryn or MintDock is already running. Right-click the dock and quit the running version first."),L"Aeryn 1.1.2",MB_OK);
  return 0;
 }
 resetFonts(GetDpiForSystem());
 WNDCLASS wc={0};wc.hInstance=inst;wc.lpfnWndProc=proc;
 wc.lpszClassName=L"Aeryn100";wc.hCursor=LoadCursor(NULL,IDC_HAND);
 if(!RegisterClass(&wc))return 1;
 CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);load();
 if(pinFor(L"#ChatGPTDesktop")>=0){
   int prior=chatIndex(),pending=pinFor(L"#ChatGPTDesktop");
   if(prior>=0&&prior!=pending)removePin(pending);
   else pinChat();
   save();
  }
 // Apply once to existing layouts. Explicit unpinning must survive a restart.
 if(config[0]&&!GetPrivateProfileInt(L"Dock",L"ChatPin092",0,config)){
  if(chatIndex()<0){pinChat();save();}
  if(chatIndex()>=0)WritePrivateProfileString(L"Dock",L"ChatPin092",L"1",config);
 }
 dock=CreateWindowEx(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_TOPMOST,wc.lpszClassName,L"Aeryn",WS_POPUP,
  0,0,px(370),px(HEIGHT),NULL,NULL,inst,NULL);
 if(!dock)return 1;
 DragAcceptFiles(dock,TRUE);
 WNDCLASS card={0};card.hInstance=inst;card.lpfnWndProc=powerProc;card.lpszClassName=L"AerynPower100";
 card.hCursor=LoadCursor(NULL,IDC_HAND);
 if(RegisterClass(&card))powerCard=CreateWindowEx(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,card.lpszClassName,L"",WS_POPUP,
    0,0,1,1,dock,NULL,inst,NULL);
 WNDCLASS sensor={0};sensor.hInstance=inst;sensor.lpfnWndProc=edgeProc;sensor.lpszClassName=L"AerynEdge100";
 sensor.hCursor=LoadCursor(NULL,IDC_ARROW);sensor.hbrBackground=GetStockObject(BLACK_BRUSH);
 RegisterClass(&sensor);
 WNDCLASS pw={0};pw.hInstance=inst;pw.lpfnWndProc=panelProc;pw.lpszClassName=L"AerynPreview100";
 pw.hCursor=LoadCursor(NULL,IDC_HAND);
 if(RegisterClass(&pw))panel=CreateWindowEx(WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE,pw.lpszClassName,L"",WS_POPUP,
   0,0,1,1,dock,NULL,inst,NULL);
 region();
 SetLayeredWindowAttributes(dock,0,opacity(8),LWA_ALPHA);
 if(GetDpiForWindow(dock)!=(UINT)scale)resetFonts(GetDpiForWindow(dock));
 motionPrefs();
 DWORD events[]={EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_MOVESIZEEND,EVENT_SYSTEM_MINIMIZEEND};
 fallback=FALSE;
 for(int i=0;i<3;i++){
  hooks[i]=SetWinEventHook(events[i],events[i],NULL,changed,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
  if(!hooks[i])fallback=TRUE;
 }
 // Infrequent recovery for missed snap, remote session or work area changes.
 SetTimer(dock,CHECK,fallback?2000:60000,NULL);
 shellEvent=RegisterWindowMessage(L"SHELLHOOK");
 if(shellEvent&&!RegisterShellHookWindow(dock))shellEvent=0;
 hotkeyOK=RegisterHotKey(dock,BAR_HOTKEY,MOD_CONTROL|MOD_ALT|MOD_NOREPEAT,VK_F10);
 ready=TRUE;statusTimer();
 displayNotice=RegisterPowerSettingNotification(dock,&displayState,DEVICE_NOTIFY_WINDOW_HANDLE);
 if(!fromLogin&&!*args&&config[0]&&!GetPrivateProfileInt(L"Dock",L"AerynLoginAsked100",0,config)){
  enum LoginState state=loginStatus();
  if(state==LOGIN_OFF||state==LOGIN_OLD){
   menuOpen=1;
   WCHAR previous[MAX_PATH];
   int choice=MessageBox(dock,oldLogin(previous)?UI(L"Den bisherigen MintDock-Autostart durch Aeryn ersetzen? Bei Nein bleibt MintDock im Autostart.",L"Replace MintDock with Aeryn at sign-in? Choose No to keep MintDock."):UI(L"Aeryn aus diesem Ordner bei jeder Windows-Anmeldung starten? Du kannst das im Rechtsklickmenü wieder abschalten.",L"Start Aeryn from this folder whenever you sign in? You can turn this off in the right-click menu."),UI(L"Aeryn 1.1.2 · Autostart",L"Aeryn 1.1.2 · Startup"),MB_YESNO|MB_ICONQUESTION|MB_SETFOREGROUND);
   menuOpen=0;
   if(choice==IDYES)changeLogin(state,FALSE);
  }
  WritePrivateProfileString(L"Dock",L"AerynLoginAsked100",L"1",config);
 }
 if(!asleep){grace(4000);scheduleClock();tick();}
 if(fromLogin)SetTimer(dock,LOGIN_READY,1000,NULL);
 else if(lstrcmpiA(args,"--safe"))enterReplacement();
 queueRefresh();
 MSG m;while(GetMessage(&m,NULL,0,0)>0){TranslateMessage(&m);DispatchMessage(&m);}
 if(folderIcon)DestroyIcon(folderIcon);
 for(int i=0;i<PINS;i++)if(pics[i])DestroyIcon(pics[i]);
 dropFonts();CoUninitialize();CloseHandle(lock);return 0;
}
