#include "hello_appui.h"
#include "hello_view.h"
#include "storage_service.h"
#include <avkon.hrh>
#include <uikon.hrh>
CHelloAppUi::CHelloAppUi():iView(0),iStorage(0){}
CHelloAppUi::~CHelloAppUi(){ delete iStorage; if(iView){ RemoveFromStack(iView); delete iView; } }
void CHelloAppUi::ConstructL(){ BaseConstructL(); iView=CHelloView::NewL(ClientRect()); AddToStackL(iView); TRAPD(err,iStorage=CStorageService::NewL());if(err!=KErrAlreadyExists)User::LeaveIfError(err); }
void CHelloAppUi::HandleCommandL(TInt aCommand){ if(aCommand==EAknSoftkeyExit || aCommand==EEikCmdExit || aCommand==EAknSoftkeyBack){ Exit(); } }
TKeyResponse CHelloAppUi::HandleKeyEventL(const TKeyEvent& aKeyEvent,TEventCode aType){ if(aType==EEventKey && aKeyEvent.iCode=='7'){ Exit(); return EKeyWasConsumed; } return EKeyWasNotConsumed; }
