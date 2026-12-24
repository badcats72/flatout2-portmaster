#pragma once
#include "guest_memory.h"
#include <map>
#include <set>
#include <algorithm>
#include <vector>
#include <cstdlib>
#include <cstdio>
#include <execinfo.h>

// Guest heap addresses and opaque handles never depend on host malloc pointers.
// Calls are serialized by the guest machine lock.
class GuestHeaps {
    struct Block { uint32_t capacity, requested, caller = 0; };   // caller: the guest return address of the allocation (FO2_HEAP_STATS=2)
    struct Heap { uint32_t options, maximum; uint64_t live{}; std::map<uint32_t,Block> blocks; };
    GuestMemory& memory_;
public:
#if UINTPTR_MAX > 0xffffffffu
    static constexpr uint32_t firstArena=0x10000000u,firstArenaEnd=0x1f000000u,secondArena=0x30000000u,secondArenaSize=0x40000000u;
#else
    // 32-bit host: two ~480 MB arenas around the 16 MB stack at 0x20000000,
    // all inside GuestMemory's 1 GB.
    static constexpr uint32_t firstArena=0x01000000u,firstArenaEnd=0x1f000000u,secondArena=0x22000000u,secondArenaSize=0x1e000000u;
#endif
private:
    // Free ranges by address (coalescing) and by size (best fit in O(log n): a first-fit walk over the
    // address map took a third of a game thread once its heap was fragmented).
    std::map<uint32_t,uint32_t> free_;
    std::set<std::pair<uint32_t,uint32_t>> bySize_;   // (size, address)
    std::map<uint32_t,Heap> heaps_;
    uint32_t next_=0xf0000104u;
    void addFree(uint32_t address,uint32_t size) { free_[address]=size; bySize_.emplace(size,address); }
    std::map<uint32_t,uint32_t>::iterator eraseFree(std::map<uint32_t,uint32_t>::iterator it) {
        bySize_.erase({it->second,it->first}); return free_.erase(it);
    }
    void release(uint32_t address,uint32_t capacity) {
        auto next=free_.lower_bound(address);
        if (next!=free_.begin()) {
            auto before=std::prev(next);
            if (uint64_t(before->first)+before->second==address) {
                address=before->first; capacity+=before->second; eraseFree(before);
            }
        }
        next=free_.lower_bound(address);
        if (next!=free_.end() && uint64_t(address)+capacity==next->first) {
            capacity+=next->second; eraseFree(next);
        }
        addFree(address,capacity);
    }
public:
    static constexpr uint32_t process=0xf0000100u;
    // FO2_HEAP_STATS=2 (tests): where each block was allocated from (set by the runtime: the guest return address).
    uint32_t (*callerOf)() = nullptr;
    // Called before a block is freed (the music files: its pages go back to plain memory).
    void (*onFree)(uint32_t address,uint32_t capacity) = nullptr;
    explicit GuestHeaps(GuestMemory& memory):memory_(memory) {
        heaps_.emplace(process,Heap{0,0,0,{}});
        addFree(firstArena,firstArenaEnd-firstArena); addFree(secondArena,secondArenaSize);
    }
    uint32_t create(uint32_t options,uint32_t initial,uint32_t maximum) {
        if (maximum && initial>maximum) return 0;
        uint32_t id=next_; next_+=4; heaps_.emplace(id,Heap{options,maximum,0,{}}); return id;
    }
    bool destroy(uint32_t heap) {
        auto h=heaps_.find(heap); if (h==heaps_.end() || heap==process) return false;
        for (auto& b:h->second.blocks) { if(onFree) onFree(b.first,b.second.capacity); release(b.first,b.second.capacity); }
        heaps_.erase(h); return true;
    }
    uint32_t alloc(uint32_t heap,uint32_t flags,uint32_t bytes) {
        auto h=heaps_.find(heap); if(h==heaps_.end()) return 0;
        uint64_t capacity=(uint64_t(std::max(bytes,1u))+15)&~uint64_t(15);
        if (capacity>UINT32_MAX || (h->second.maximum &&
            (bytes>=0x7fff8u || h->second.live+capacity>h->second.maximum))) return 0;
        // Blocks of 1 MB and more start on a page: their whole pages can then be replaced by a file mapping (the music,
        // guest_runtime.cpp musicFiles). The leading gap goes back to the free list.
        const bool pageAligned=capacity>=(1u<<20);
        auto fit=bySize_.lower_bound({static_cast<uint32_t>(capacity+(pageAligned?4096u:0u)),0u});
        if(fit==bySize_.end()) {
            if ((flags|h->second.options)&4) throw std::bad_alloc();
            return 0;
        }
        const uint32_t start=fit->second, span=fit->first;
        const uint32_t address=pageAligned?((start+4095u)&~4095u):start, lead=address-start;
        const uint32_t remaining=span-lead-static_cast<uint32_t>(capacity);
        memory_.commit(address,capacity);
        eraseFree(free_.find(start)); if(lead) addFree(start,lead); if(remaining) addFree(address+static_cast<uint32_t>(capacity),remaining);
        h->second.blocks[address]={static_cast<uint32_t>(capacity),bytes,callerOf?callerOf():0u}; h->second.live+=capacity;
        { static const bool trace=[]{const char* e=std::getenv("FO2_HEAP_STATS");return e&&(e[0]=='1'||e[0]=='2');}();
          if(trace&&capacity>=(1u<<20)) std::printf("[FO2 HEAP] alloc %u KB at %08x, heap %08x, flags %x, from %08x\n",unsigned(capacity>>10),address,heap,flags|h->second.options,callerOf?callerOf():0u); }
        if(callerOf&&capacity>=(1u<<20)){void* bt[12];const int n=backtrace(bt,12);std::printf("[FO2 HEAP] bt %u KB:",unsigned(capacity>>10));for(int i=0;i<n;++i)std::printf(" %lx",(unsigned long)reinterpret_cast<uintptr_t>(bt[i]));std::printf("\n");}
        if(flags&8) std::memset(memory_.address(address,capacity),0,capacity);
        return address;
    }
    bool free(uint32_t heap,uint32_t address) {
        auto h=heaps_.find(heap); if(h==heaps_.end()) return false;
        if(!address) return true;
        auto b=h->second.blocks.find(address); if(b==h->second.blocks.end()) return false;
        if(onFree) onFree(address,b->second.capacity);
        release(address,b->second.capacity); h->second.live-=b->second.capacity; h->second.blocks.erase(b); return true;
    }
    // Test statistics: bytes in live blocks, blocks, and the highest used address of each arena.
    void stats(uint64_t& live,uint64_t& blocks,uint32_t& top1,uint32_t& top2) const {
        live=0;blocks=0;top1=firstArena;top2=secondArena;
        for(auto& h:heaps_) for(auto& b:h.second.blocks) {
            live+=b.second.capacity;++blocks;const uint32_t end=b.first+b.second.capacity;
            if(b.first<firstArenaEnd) top1=std::max(top1,end); else top2=std::max(top2,end);
        }
    }
    // Test statistics: live bytes and blocks by allocating caller (FO2_HEAP_STATS=2).
    template<class F> void eachBlock(F&& f) const { for(auto& h:heaps_) for(auto& b:h.second.blocks) f(b.first,b.second.capacity,b.second.caller); }
    uint32_t size(uint32_t heap,uint32_t address) const {
        auto h=heaps_.find(heap); if(h==heaps_.end()) return UINT32_MAX;
        auto b=h->second.blocks.find(address); return b==h->second.blocks.end()?UINT32_MAX:b->second.capacity;
    }
    uint32_t realloc(uint32_t heap,uint32_t flags,uint32_t address,uint32_t bytes) {
        auto h=heaps_.find(heap); if(h==heaps_.end()) return 0;
        auto b=h->second.blocks.find(address); if(b==h->second.blocks.end()) return 0;
        auto old=b->second;
        if(h->second.maximum && bytes>=0x7fff8u) return 0;
        if(bytes<=old.capacity) {
            if((flags&8) && bytes>old.requested) std::memset(memory_.address(address+old.requested,bytes-old.requested),0,bytes-old.requested);
            b->second.requested=bytes; return address;
        }
        uint64_t capacity=(uint64_t(bytes)+15)&~uint64_t(15);
        if(capacity>UINT32_MAX) return 0;
        auto adjacent=free_.find(address+old.capacity);
        if(adjacent!=free_.end() && adjacent->second>=capacity-old.capacity &&
            (!h->second.maximum || h->second.live+capacity-old.capacity<=h->second.maximum)) {
            uint32_t remaining=adjacent->second-static_cast<uint32_t>(capacity-old.capacity);
            memory_.commit(address,capacity); eraseFree(adjacent);
            if(remaining) addFree(address+static_cast<uint32_t>(capacity),remaining);
            if(flags&8) std::memset(memory_.address(address+old.requested,bytes-old.requested),0,bytes-old.requested);
            h->second.live+=capacity-old.capacity; b->second.capacity=static_cast<uint32_t>(capacity); b->second.requested=bytes; return address;
        }
        if(flags&16) return 0;
        uint32_t moved=alloc(heap,flags,bytes); if(!moved) return 0;
        std::memcpy(memory_.address(moved,bytes),memory_.address(address,old.requested),std::min(old.requested,bytes));
        free(heap,address); return moved;
    }
};

inline void testGuestHeaps(GuestMemory& memory) {
    GuestHeaps h(memory);
    auto heap=h.create(0,0,0), other=h.create(0,0,0);
    auto a=h.alloc(heap,8,31), barrier=h.alloc(heap,0,64);
    auto* p=static_cast<unsigned char*>(memory.address(a,31));
    for(unsigned i=0;i<31;++i) { if(p[i]) throw std::runtime_error("Heap zero initialization failed"); p[i]=static_cast<unsigned char>(i+1); }
    if(h.free(other,a) || h.realloc(heap,16,a,4096)) throw std::runtime_error("Heap ownership/in-place semantics failed");
    auto b=h.realloc(heap,8,a,4096); if(!b || b==a) throw std::runtime_error("Heap moved growth failed");
    auto* q=static_cast<unsigned char*>(memory.address(b,4096));
    for(unsigned i=0;i<4096;++i) if(q[i]!=(i<31?i+1:0)) throw std::runtime_error("Heap realloc preservation/zero tail failed");
    if(!h.free(heap,b) || h.free(heap,b) || !h.free(heap,barrier) || !h.destroy(heap)) throw std::runtime_error("Heap free/destroy failed");
    auto reused=h.alloc(other,0,31);
    if(reused!=a) throw std::runtime_error("Heap freed range reuse failed");
    h.destroy(other);
}
