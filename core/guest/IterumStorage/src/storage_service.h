#ifndef ITERUM_STORAGE_SERVICE_H
#define ITERUM_STORAGE_SERVICE_H
#include <e32base.h>
#include <f32file.h>
// Optional native guest service. Host accesses this single aligned RAM page
// only when the user enables the bridge. All file I/O uses the real RFs API.
class CStorageService : public CBase {
public:
 static CStorageService* NewL();
 ~CStorageService();
private:
 CStorageService();
 void ConstructL();
 static TInt Tick(TAny*);
 void Poll();
 void ExecuteL();
 TFileName PathL(TInt offset);
 void Put32(TInt offset,TUint32 n);
 TUint32 Get32(TInt offset) const;
 void DataSize(TInt n);
 RMutex iOwner;
 RFs iFs;
 CPeriodic* iTimer;
 TUint8* iAllocation;
 TUint8* iPage;
};
#endif
