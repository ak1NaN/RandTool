#pragma once
#include <vector>
#include <cstring>
#include <algorithm>
using ULONG=fl::ByteCount;
constexpr int S_OK=0;
class IStream final:public fl::Stream{
    std::vector<unsigned char> data;
    size_t pos=0;
    ULONG ref=1;
public:
    void QueryInterface()override{}
    ULONG AddRef()override{return ++ref;}
    ULONG Release()override{auto left=--ref;if(!left)delete this;return left;}
    long Read(void* bytes,ULONG n,ULONG* count)override{
        size_t actual=std::min(size_t(n),data.size()-pos);
        if(actual)std::memcpy(bytes,data.data()+pos,actual);
        pos+=actual;
        if(count)*count=actual;
        return actual!=n;
    }
    long Write(const void* bytes,ULONG n,ULONG* count)override{
        if(pos+n>data.size())data.resize(pos+n);
        if(n)std::memcpy(data.data()+pos,bytes,n);
        pos+=n;
        if(count)*count=n;
        return 0;
    }
    void rewind(){pos=0;}
};
