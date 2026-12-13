#pragma once
#include "HeadwearAPI.h"
namespace HeadwearAPI {
// The provider keeps its baseline alive until a synchronous detach returns its lease.
class Lease {
 void* owner_=nullptr;Detach detach_=nullptr;bool revoking_=false;
public:
 bool Held()const{return owner_!=nullptr;}
 bool Acquire(void* owner,Detach detach){if(!owner||!detach||Held()||revoking_)return false;owner_=owner;detach_=detach;return true;}
 void Release(void* owner){if(owner_==owner){owner_=nullptr;detach_=nullptr;}}
 bool Revoke(){if(revoking_)return false;revoking_=true;if(owner_){auto callback=detach_;auto owner=owner_;callback(owner);}revoking_=false;return !Held();}
};
}
