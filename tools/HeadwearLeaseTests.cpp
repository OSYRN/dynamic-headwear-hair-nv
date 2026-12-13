#include "HeadwearLease.h"
#include <cstdio>
#include <stdexcept>
static void Check(bool v,const char* s){if(!v)throw std::runtime_error(s);}
struct Consumer {HeadwearAPI::Lease* lease;bool hasBorrowedBuffer=true;bool detached=false;static void __cdecl Detach(void* p){auto c=(Consumer*)p;c->hasBorrowedBuffer=false;c->detached=true;c->lease->Release(c);}};
static void __cdecl Refuse(void*){}
struct Batch {
 struct Owner {Batch* batch;unsigned index;};
 HeadwearAPI::Lease leases[2];Owner owners[2]{{this,0},{this,1}};bool restored[2]{};unsigned callbacks=0;
 static void __cdecl DetachAll(void* p){auto batch=((Owner*)p)->batch;batch->callbacks++;for(unsigned i=0;i<2;i++){batch->restored[i]=true;batch->leases[i].Release(&batch->owners[i]);}}
};
static void MultiPart(){Batch batch;for(unsigned i=0;i<2;i++)Check(batch.leases[i].Acquire(&batch.owners[i],Batch::DetachAll),"Multi-part lease failed");for(auto& lease:batch.leases)Check(lease.Revoke(),"Multi-part baseline released before detach");Check(batch.callbacks==1&&batch.restored[0]&&batch.restored[1],"Detach-all did not return both hair-part leases exactly once");}
int main(){try{MultiPart();static_assert(sizeof(HeadwearAPI::View)==32&&sizeof(HeadwearAPI::Interface)==20);HeadwearAPI::Lease lease;Consumer first{&lease},second{&lease};Check(!lease.Acquire(nullptr,Consumer::Detach),"Null owner accepted");Check(!lease.Acquire(&first,nullptr),"Null detach accepted");Check(lease.Acquire(&first,Consumer::Detach),"First consumer rejected");Check(!lease.Acquire(&second,Consumer::Detach),"Two writers leased the same baseline");lease.Release(&second);Check(lease.Held(),"Wrong owner returned another lease");Check(lease.Revoke(),"Synchronous detach failed");Check(first.detached&&!first.hasBorrowedBuffer&&!lease.Held(),"Baseline freed before consumer detach");Check(lease.Revoke(),"Empty revoke failed");Check(lease.Acquire(&second,Consumer::Detach),"Fresh scene could not acquire a new lease");Check(lease.Revoke()&&second.detached,"Second scene did not detach");Check(lease.Acquire(&first,Refuse),"Refusal fixture setup failed");Check(!lease.Revoke()&&lease.Held(),"Uncooperative consumer allowed its baseline to be freed");lease.Release(&first);Check(lease.Revoke(),"Refusal recovery failed");HeadwearAPI::Vertex v{};float pin=0;HeadwearAPI::View view{sizeof(view),HeadwearAPI::Version,&first,&second,&v,&pin,1,0};Check(HeadwearAPI::Valid(view,&first,&second,1),"Valid view rejected");view.version++;Check(!HeadwearAPI::Valid(view,&first,&second,1),"Unknown ABI accepted");printf("PASS ABI sizes, single writer, owner checks, synchronous detach, scene reacquisition, refused-detach retention version rejection and multi-part detach-all\n");return 0;}catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}}

