#include "storage_service.h"
#include <e32std.h>
#include <e32base.h>
#include <f32file.h>
namespace {
const TInt KPage=4096, KData=1088, KMaxData=KPage-KData;
const TInt KState=20, KOp=28, KResult=32, KArg=36, KLength=40, KPath1=64, KPath2=576;
// Version 1 mailbox, intentionally page-contained even on non-contiguous heaps.
const TUint8 KMagic[16]={'I','T','E','R','U','M','S','T','O','R','E','0','2','1','!','!'};
}
CStorageService::CStorageService():iTimer(0),iAllocation(0),iPage(0){}
CStorageService* CStorageService::NewL(){
 CStorageService* self=new(ELeave) CStorageService;CleanupStack::PushL(self);self->ConstructL();CleanupStack::Pop(self);return self;
}
CStorageService::~CStorageService(){
 if(iTimer){iTimer->Cancel();delete iTimer;}
 if(iPage)Mem::FillZ(iPage,KPage);User::Free(iAllocation);iFs.Close();iOwner.Close();
}
void CStorageService::ConstructL(){
 _LIT(KOwner,"ITERUMStorage021");
 User::LeaveIfError(iOwner.CreateGlobal(KOwner));
 User::LeaveIfError(iFs.Connect());
 iAllocation=(TUint8*)User::AllocL(2*KPage);
 iPage=(TUint8*)(((TUint32)iAllocation+KPage-1)&~(KPage-1));
 Mem::FillZ(iPage,KPage);Put32(16,1);Mem::Copy(iPage,KMagic,16);
 iTimer=CPeriodic::NewL(CActive::EPriorityLow);
 iTimer->Start(TTimeIntervalMicroSeconds32(100000),TTimeIntervalMicroSeconds32(100000),TCallBack(Tick,this));
}
TUint32 CStorageService::Get32(TInt offset)const{const volatile TUint8* p=iPage+offset;return TUint32(p[0])|(TUint32(p[1])<<8)|(TUint32(p[2])<<16)|(TUint32(p[3])<<24);}
void CStorageService::Put32(TInt offset,TUint32 n){volatile TUint8* p=iPage+offset;for(TInt j=0;j<4;++j)p[j]=(TUint8)(n>>(8*j));}
void CStorageService::DataSize(TInt n){Put32(KLength,n);}
TInt CStorageService::Tick(TAny* p){((CStorageService*)p)->Poll();return 1;}
void CStorageService::Poll(){
 if(Get32(KState)!=1)return;
 Put32(KState,2);
 TRAPD(err,ExecuteL());
 if(err!=KErrNone)DataSize(0);
 Put32(KResult,(TUint32)err);
 Put32(KState,3);
}
TFileName CStorageService::PathL(TInt offset){
 const TUint16* p=(const TUint16*)(iPage+offset);TInt len=0;
 while(len<256&&p[len])++len;
 if(len<3||len>=256||(p[0]!='C'&&p[0]!='E')||p[1]!=':'||p[2]!='\\')User::Leave(KErrArgument);
 TInt start=3;
 for(TInt j=3;j<=len;++j){
  if(j==len||p[j]=='\\'){
   TInt n=j-start;
   if((n==1&&p[start]=='.')||(n==2&&p[start]=='.'&&p[start+1]=='.')||(!n&&j!=len))User::Leave(KErrArgument);
   start=j+1;
  }else if(p[j]<32||p[j]==':'||p[j]=='*'||p[j]=='?'||p[j]=='/'||p[j]=='"'||p[j]=='<'||p[j]=='>'||p[j]=='|')User::Leave(KErrArgument);
 }
 return TFileName(TPtrC(p,len));
}
void CStorageService::ExecuteL(){
 const TUint32 op=Get32(KOp),arg=Get32(KArg),length=Get32(KLength);
 if(length>KMaxData||arg>0x7fffffffU)User::Leave(KErrArgument);
 TPtr8 data(iPage+KData,(TInt)length,KMaxData);
 if(op==10){ // Optional PC clock setting via native public API.
  if(arg==1){
   if(length!=24)User::Leave(KErrArgument);
   TInt y=Get32(KData),m=Get32(KData+4),d=Get32(KData+8),h=Get32(KData+12),n=Get32(KData+16),s=Get32(KData+20);
   if(y<1980||y>2099||m<1||m>12||d<1||d>31||h<0||h>23||n<0||n>59||s<0||s>59)User::Leave(KErrArgument);
   TDateTime dt;User::LeaveIfError(dt.Set(y,(TMonth)(m-1),d-1,h,n,s,0));
   User::LeaveIfError(User::SetHomeTime(TTime(dt)));
  }else if(arg!=0)User::Leave(KErrArgument);
  TTime now;now.HomeTime();TDateTime dt=now.DateTime();
  Put32(KData,dt.Year());Put32(KData+4,dt.Month()+1);Put32(KData+8,dt.Day()+1);
  Put32(KData+12,dt.Hour());Put32(KData+16,dt.Minute());Put32(KData+20,dt.Second());DataSize(24);return;
 }
 TFileName path=PathL(KPath1);DataSize(0);
 if(op==1){
  if(path[path.Length()-1]!='\\')path.Append('\\');
  if(path.Length()>=path.MaxLength())User::Leave(KErrArgument);path.Append('*');
  CDir* entries=0;User::LeaveIfError(iFs.GetDir(path,KEntryAttMaskSupported,ESortByName,entries));
  CleanupStack::PushL(entries);
  TInt pos=0,index=(TInt)arg;
  if(index>entries->Count())User::Leave(KErrArgument);
  while(index<entries->Count()){
   const TEntry& e=(*entries)[index];TInt n=e.iName.Length(),bytes=12+2*n;
   if(pos+bytes>KMaxData)break;
   Put32(KData+pos,e.iAtt);Put32(KData+pos+4,e.iSize);Put32(KData+pos+8,n);
   Mem::Copy(iPage+KData+pos+12,e.iName.Ptr(),2*n);pos+=bytes;++index;
  }
  Put32(KArg,index==entries->Count()?0xffffffffU:(TUint32)index);
  DataSize(pos);CleanupStack::PopAndDestroy(entries);return;
 }
 if(op==2){
  TVolumeInfo v;User::LeaveIfError(iFs.Volume(v,path[0]-'A'));
  Put32(KData,v.iSize.Low());Put32(KData+4,v.iSize.High());Put32(KData+8,v.iFree.Low());Put32(KData+12,v.iFree.High());DataSize(16);return;
 }
 if(op==3||op==4||op==5){
  RFile f;TInt err;
  if(op==3)err=f.Open(iFs,path,EFileRead|EFileShareReadersOnly);
  else if(op==4)err=f.Create(iFs,path,EFileWrite|EFileShareExclusive);
  else err=f.Open(iFs,path,EFileWrite|EFileShareExclusive);
  User::LeaveIfError(err);CleanupClosePushL(f);
  TInt fileSize=0;User::LeaveIfError(f.Size(fileSize));
  if(op==3){
   if(arg>(TUint32)fileSize)User::Leave(KErrArgument);
   data.SetLength(0);User::LeaveIfError(f.Read((TInt)arg,data,KMaxData));DataSize(data.Length());
  }else if(op==5){
   if(arg!=(TUint32)fileSize)User::Leave(KErrArgument);
   User::LeaveIfError(f.Write((TInt)arg,data));User::LeaveIfError(f.Flush());
  }
  CleanupStack::PopAndDestroy(&f);return;
 }
 if(path.Length()==3)User::Leave(KErrAccessDenied);
 if(op==6){if(path[path.Length()-1]!='\\')path.Append('\\');User::LeaveIfError(iFs.MkDir(path));return;}
 if(op==7){
  TEntry e;User::LeaveIfError(iFs.Entry(path,e));
  if(e.IsDir()){if(path[path.Length()-1]!='\\')path.Append('\\');User::LeaveIfError(iFs.RmDir(path));}
  else User::LeaveIfError(iFs.Delete(path));return;
 }
 if(op==8){
  TFileName dst=PathL(KPath2);if(dst.Length()==3||path[0]!=dst[0])User::Leave(KErrArgument);
  TEntry e;TInt err=iFs.Entry(dst,e);if(err==KErrNone)User::Leave(KErrAlreadyExists);
  if(err!=KErrNotFound&&err!=KErrPathNotFound)User::Leave(err);
  User::LeaveIfError(iFs.Rename(path,dst));return;
 }
 User::Leave(KErrNotSupported);
}
