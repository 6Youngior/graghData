// Fixed-budget directed K-hop reachability: offline comparative experiment.
// g++ -O3 -march=native -std=c++17 fixed_k.cpp -o fixed_k
// The runner writes little-endian CSR plus verified workloads; not a network service.
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include <sched.h>
#include <sys/resource.h>
using U=uint64_t; using I=uint32_t; using V=std::vector<I>;
using S=std::vector<int32_t>; using W=std::vector<U>; using B=std::vector<uint8_t>;
using Query=std::array<I,3>;
template<class T> void read(T *p, size_t n){if(n&&std::fread(p,sizeof(T),n,stdin)!=n)throw std::runtime_error("truncated experiment input");}
size_t peak_rss(){
    // Linux exec may inherit the resource-usage maximum from its Python parent.
    // VmHWM is the high-water mark of this particular exec's address space.
    std::FILE* f=std::fopen("/proc/self/status","r");
    if(!f)throw std::runtime_error("cannot read Linux VmHWM");
    char line[512];size_t kib=0;
    while(std::fgets(line,sizeof(line),f))if(std::sscanf(line,"VmHWM: %zu kB",&kib)==1)break;
    std::fclose(f);if(!kib)throw std::runtime_error("VmHWM absent");return kib*1024;
}
auto stamp(){return std::chrono::steady_clock::now();}
double sec(decltype(stamp()) b){return std::chrono::duration<double>(stamp()-b).count();}
struct Limit:std::runtime_error{using runtime_error::runtime_error;};
size_t packed(size_t n,size_t d){return n/d+(n%d!=0);}
void require(bool x,const char *reason){if(!x)throw std::runtime_error(reason);}
struct CSR{
    V p,e;
    void input(I n,I m){
        p.resize(size_t(n)+1);e.resize(m);read(p.data(),p.size());read(e.data(),e.size());
        require(p.front()==0&&p.back()==m&&std::is_sorted(p.begin(),p.end()),"invalid offsets");
        require(std::all_of(e.begin(),e.end(),[&](I v){return v<n;}),"invalid vertex");
        for(I i=0;i<n;++i)require(std::is_sorted(e.begin()+p[i],e.begin()+p[i+1])&&
            std::adjacent_find(e.begin()+p[i],e.begin()+p[i+1])==e.begin()+p[i+1],"unsorted or repeated CSR adjacency");
    }
    size_t bytes()const{return (p.size()+e.size())*sizeof(I);}
    bool empty(I v)const{return p[v]==p[v+1];}
};
struct Graph{
    I n=0,m=0,k=0;CSR a,b; S rank;V cover;
    void input(){
        uint32_t header[4];read(header,4);require(header[0]==0x46584b31u,"bad input magic");
        n=header[1];m=header[2];k=header[3];require(n&&n<INT32_MAX&&m<INT32_MAX&&k>=1&&k<256,"range");
        a.input(n,m);b.input(n,m);
        // Both lists participate in endpoint equivalence; a merely sorted but
        // unrelated reverse CSR cannot certify the same directed graph.
        for(I u=0;u<n;++u)for(I j=a.p[u];j<a.p[u+1];++j){
            I v=a.e[j];
            require(std::binary_search(b.e.begin()+b.p[v],b.e.begin()+b.p[v+1],u),"reverse CSR is not the transpose");
        }
        rank.resize(n);read(rank.data(),n);
        for(I u=0;u<n;++u)if(rank[u]>=0){require(I(rank[u])==cover.size(),"noncanonical cover");cover.push_back(u);}
        if(cover.empty()&&m)throw std::runtime_error("no cover");
        for(I u=0;u<n;++u)if(rank[u]<0)for(I i=a.p[u];i<a.p[u+1];++i)require(rank[a.e[i]]>=0,"not a vertex cover");
    }
    size_t bytes()const{return a.bytes()+b.bytes()+sizeof(I)*(rank.size()+cover.size());}
    void make_cover(){
        B taken(n);
        for(I u=0;u<n;++u)for(I j=a.p[u];j<a.p[u+1];++j){I v=a.e[j];if(!taken[u]&&!taken[v])taken[u]=taken[v]=1;}
        rank.assign(n,-1);cover.clear();
        for(I u=0;u<n;++u)if(taken[u]){rank[u]=cover.size();cover.push_back(u);}
    }
    static Graph make(I n,I k,std::vector<std::pair<I,I>> es){
        Graph g;g.n=n;g.k=k;
        std::sort(es.begin(),es.end());es.erase(std::unique(es.begin(),es.end()),es.end());g.m=es.size();
        auto fill=[&](CSR&c){
            c.p.assign(n+1,0);for(auto [u,v]:es){++c.p[u+1];c.e.push_back(v);}
            std::partial_sum(c.p.begin(),c.p.end(),c.p.begin());
        };
        fill(g.a);for(auto &p:es)std::swap(p.first,p.second);
        std::sort(es.begin(),es.end());fill(g.b);g.make_cover();return g;
    }
};
// Independent level-frontier BFS oracle (does not access a constructed index).
struct LevelBFS{
    const CSR &a; V seen,queue,next;I epoch=0;
    LevelBFS(const CSR&a):a(a),seen(a.p.size()-1){}
    template<class Visit> bool visit(I s,I k,Visit op){
        if(++epoch==0){std::fill(seen.begin(),seen.end(),0);epoch=1;}
        queue.assign(1,s);seen[s]=epoch;
        for(I d=0;d<=k&&!queue.empty();++d){
            for(I u:queue)if(op(u,d))return true;
            if(d==k)break;
            next.clear();
            for(I u:queue)for(I i=a.p[u];i<a.p[u+1];++i){
                I v=a.e[i];if(seen[v]!=epoch){seen[v]=epoch;next.push_back(v);}
            }
            queue.swap(next);
        }
        return false;
    }
    bool reach(I s,I t,I k){return visit(s,k,[&](I v,I){return v==t;});}
};
template<typename T>
void emit_array(const std::vector<T>&xs){std::printf("[");for(size_t i=0;i<xs.size();++i)std::printf("%s%.8f",i?",":"",double(xs[i]));std::printf("]");}

// C++ reimplementation of archived K-Reach kernels; row-streaming build avoids
// the repository prototype's uint8[c,c] construction table. Cover is unchanged.
struct Core{
    const Graph&g;I c,stride;std::string mode;bool use_dense=false,use_u16=false,dom=false,join=false;
    S drow;W off;V ids32;std::vector<uint16_t> ids16;B codes,dense;
    CSR ro,ri,po[2],pi[2];
    Core(const Graph&g,std::string mode):g(g),c(g.cover.size()),stride(packed(c,4)),mode(std::move(mode)){
        require(g.k>=2,"K-Reach baseline needs k>=2");
        dom=(this->mode=="k-dominance"||this->mode=="k-dominance16"||this->mode=="k-dominance-join"||this->mode=="k-dense-dominance");
        join=(this->mode=="k-join"||this->mode=="k-dominance-join");
        use_dense=(this->mode=="k-dense"||this->mode=="k-dense-dominance");
        use_u16=((this->mode=="k-hybrid16"||this->mode=="k-dominance16")&&c<=65536);
        encode();
        make(g.a,ro);make(g.b,ri);
        if(dom)prune();
    }
    void make(const CSR&a,CSR&b){
        b.p.reserve(g.n+1);b.p.push_back(0);
        for(I u=0;u<g.n;++u){
            if(g.rank[u]<0)for(I j=a.p[u];j<a.p[u+1];++j)b.e.push_back(g.rank[a.e[j]]);
            b.p.push_back(b.e.size());
        }
    }
    size_t id_count()const{return use_u16?ids16.size():ids32.size();}
    I id(size_t p)const{return use_u16?ids16[p]:ids32[p];}
    size_t id_size()const{return use_u16?2:4;}
    void push(I col,I cod){
        size_t idx=id_count();
        if(use_u16)ids16.push_back(col);else ids32.push_back(col);
        if((idx&3)==0)codes.push_back(0);
        codes[idx>>2]|=uint8_t(cod<<(2*(idx&3)));
    }
    void encode(){
        size_t hits_total=0;bool used_dense=false,all_dense=true;
        off.reserve(c+1);off.push_back(0);drow.reserve(c);
        V seen(g.n),depth(g.n),q; q.reserve(g.n);std::vector<std::pair<I,uint8_t>> hits;
        for(I u=0;u<c;++u){
            q.assign(1,g.cover[u]);seen[q[0]]=u+1;depth[q[0]]=0;hits.clear();
            for(size_t j=0;j<q.size();++j){
                I v=q[j],d=depth[v];
                if(g.rank[v]>=0)hits.emplace_back(g.rank[v],d+2<=g.k?1:(d<g.k?2:3));
                if(d==g.k)continue;
                for(I h=g.a.p[v];h<g.a.p[v+1];++h){
                    I w=g.a.e[h];if(seen[w]!=u+1){seen[w]=u+1;depth[w]=d+1;q.push_back(w);}
                }
            }
            hits_total+=hits.size();
            bool dense_now=use_dense||(!join&&stride<hits.size()*id_size()+packed(hits.size(),4));
            all_dense&=dense_now;used_dense|=dense_now;
            if(dense_now){
                drow.push_back(dense.size()/stride);size_t pos=dense.size();dense.resize(pos+stride);
                for(auto [j,cod]:hits)dense[pos+j/4]|=cod<<(2*(j&3));
            }else{
                drow.push_back(-1);std::sort(hits.begin(),hits.end());for(auto [j,cod]:hits)push(j,cod);
            }
            off.push_back(id_count());
        }
        if(!used_dense){S().swap(drow);return;}
        if(all_dense){S().swap(drow);W{0}.swap(off);use_dense=true;return;}
        size_t csr_sz=(size_t(c)+1)*8+id_size()*hits_total+packed(hits_total,4);
        size_t dense_sz=size_t(c)*stride+8;
        size_t hybrid_sz=off.size()*8+drow.size()*4+codes.size()+id_size()*id_count()+dense.size();
        if(hybrid_sz<=std::min(csr_sz,dense_sz))return;
        if(csr_sz<=dense_sz){
            W pp{0};V id4;std::vector<uint16_t> id2;B cs;
            pp.reserve(size_t(c)+1);cs.reserve(packed(hits_total,4));
            if(use_u16)id2.reserve(hits_total);else id4.reserve(hits_total);
            size_t x=0;auto add=[&](I v,I cod){
                if(use_u16)id2.push_back(v);else id4.push_back(v);
                if(!(x&3))cs.push_back(0);
                cs.back()|=cod<<(2*(x++&3));
            };
            for(I u=0;u<c;++u){
                if(drow[u]>=0){
                    const uint8_t* r=dense.data()+size_t(drow[u])*stride;
                    for(I v=0;v<c;++v){I cod=(r[v/4]>>(2*(v&3)))&3;if(cod)add(v,cod);}
                }else for(size_t p=off[u];p<off[u+1];++p)add(id(p),code(p));
                pp.push_back(x);
            }
            off.swap(pp);codes.swap(cs);ids32.swap(id4);ids16.swap(id2);B().swap(dense);S().swap(drow);
        }else{
            B bb(size_t(c)*stride);
            for(I u=0;u<c;++u){
                uint8_t* r=bb.data()+size_t(u)*stride;
                if(drow[u]>=0)std::memcpy(r,dense.data()+size_t(drow[u])*stride,stride);
                else for(size_t p=off[u];p<off[u+1];++p){I v=id(p);r[v/4]|=code(p)<<(2*(v&3));}
            }
            dense.swap(bb);use_dense=true;W{0}.swap(off);S().swap(drow);B().swap(codes);V().swap(ids32);
            std::vector<uint16_t>().swap(ids16);
        }
    }
    I code(size_t p)const{return(codes[p>>2]>>(2*(p&3)))&3;}
    bool dense_row(I u)const{return use_dense||(!drow.empty()&&drow[u]>=0);}
    const uint8_t* dn(I u)const{return dense.data()+size_t(use_dense?u:drow[u])*stride;}
    I get(I u,I v)const{
        if(dense_row(u))return(dn(u)[v>>2]>>(2*(v&3)))&3;
        size_t lo=off[u],hi=off[u+1];while(lo<hi){size_t mid=(lo+hi)>>1;if(id(mid)<v)lo=mid+1;else hi=mid;}
        return lo<off[u+1]&&id(lo)==v?code(lo):0;
    }
    // Build bitset certificates directly from packed categories, no full distance table.
    void prune(){
        size_t w=packed(c,64);
        for(I limit=1;limit<=2;++limit){
            W f(size_t(c)*w),b(size_t(c)*w);V fd(c),bd(c);
            for(I u=0;u<c;++u){
                auto add=[&](I v,I code){if(code&&code<=limit){
                    f[size_t(u)*w+v/64]|=U(1)<<(v&63);b[size_t(v)*w+u/64]|=U(1)<<(u&63);++fd[u];++bd[v];
                }};
                if(dense_row(u)){const uint8_t* r=dn(u);for(I v=0;v<c;++v)add(v,(r[v/4]>>(2*(v&3)))&3);}
                else for(size_t p=off[u];p<off[u+1];++p)add(id(p),code(p));
            }
            auto pass=[&](const CSR&r,CSR&t,const W&ret,const V&d){
                t.p.reserve(size_t(g.n)+1);t.p.push_back(0);V temp;
                for(I u=0;u<g.n;++u){
                    temp.assign(r.e.begin()+r.p[u],r.e.begin()+r.p[u+1]);
                    std::sort(temp.begin(),temp.end(),[&](I x,I y){return d[x]!=d[y]?d[x]>d[y]:x<y;});
                    for(I v:temp){bool cut=false;
                        for(I j=t.p.back();j<t.e.size();++j){
                            I r=t.e[j];const U *a=ret.data()+size_t(r)*w,*b=ret.data()+size_t(v)*w;
                            if(!((a[v/64]>>(v&63))&1))continue;
                            size_t z=0;while(z<w&&(b[z]&~a[z])==0)++z;
                            if(z==w){cut=true;break;}
                        }
                        if(!cut)t.e.push_back(v);
                    }
                    std::sort(t.e.begin()+t.p.back(),t.e.end());t.p.push_back(t.e.size());
                }
            };
            pass(ro,po[limit-1],f,fd);pass(ri,pi[limit-1],b,bd);
        }
        ro=CSR{};ri=CSR{};
    }
    size_t bytes()const{
        return 4*(g.cover.size()+g.rank.size()+drow.size())+id_count()*id_size()+8*off.size()+codes.size()+dense.size()+
            (dom?po[0].bytes()+po[1].bytes()+pi[0].bytes()+pi[1].bytes():ro.bytes()+ri.bytes());
    }
    template<bool COUNT=false> bool query(I s,I t,U* p=nullptr)const{
        if(s==t)return true;
        int a=g.rank[s],b=g.rank[t];
        auto test=[&](I u,I v,I max){
            if constexpr(COUNT)++*p;
            I x=get(u,v);return x&&x<=max;
        };
        if(a>=0&&b>=0)return test(a,b,3);
        const CSR &lhs=dom?po[b>=0]:ro,&rhs=dom?pi[a>=0]:ri;
        auto accept=[&](I u,I lim){
            I l=rhs.p[t],r=rhs.p[t+1];
            if constexpr(!COUNT){
                if(join&&!dense_row(u)){
                    size_t i=off[u],end=off[u+1];
                    size_t len=end-i;I log=len?64-__builtin_clzll(len):0;
                    if(len+r-l<size_t(r-l)*(log+1)){
                        while(i<end&&l<r){
                            I a=id(i),b=rhs.e[l];
                            if(a<b)++i;else if(a>b)++l;
                            else{if(code(i)<=lim)return true;++l;++i;}
                        }
                        return false;
                    }
                }
            }
            for(;l<r;++l)if(test(u,rhs.e[l],lim))return true;
            return false;
        };
        if(a>=0)return accept(a,2);
        if(b>=0){
            for(I i=lhs.p[s];i<lhs.p[s+1];++i)if(test(lhs.e[i],b,2))return true;
            return false;
        }
        for(I i=lhs.p[s];i<lhs.p[s+1];++i)if(accept(lhs.e[i],1))return true;
        return false;
    }
};

struct Caps{size_t scratch=32ull<<20,index=256ull<<20;I stripe=2048;};
struct Classes{
    V s,t,repS,repT;CSR hop,edges;
    Graph const&g;
    static void group(const CSR&adj,V&mapping,V&rep,bool enabled){
        I n=adj.p.size()-1;mapping.resize(n);
        if(!enabled){
            rep.resize(n);std::iota(rep.begin(),rep.end(),0);mapping=rep;return;
        }
        std::unordered_map<std::string_view,I> keys;
        keys.reserve(n/3+1);
        for(I u=0;u<n;++u){
            auto key=adj.empty(u)?std::string_view():std::string_view(reinterpret_cast<const char*>(adj.e.data()+adj.p[u]),sizeof(I)*(adj.p[u+1]-adj.p[u]));
            auto [i,ins]=keys.emplace(key,rep.size());
            if(ins)rep.push_back(u);
            mapping[u]=i->second;
        }
    }
    Classes(const Graph&g,std::string_view groups):g(g){
        group(g.a,s,repS,groups=="both"||groups=="out");
        group(g.b,t,repT,groups=="both"||groups=="in");
        hop.p.reserve(repS.size()+1);edges.p.reserve(repS.size()+1);
        hop.p.push_back(0);edges.p.push_back(0);
        for(I u:repS){
            for(I i=g.a.p[u];i<g.a.p[u+1];++i){
                auto v=g.a.e[i];edges.e.push_back(t[v]);if(!g.a.empty(v))hop.e.push_back(s[v]);
            }
            auto trim=[](CSR&x){
                auto start=x.e.begin()+x.p.back();
                std::sort(start,x.e.end());x.e.erase(std::unique(start,x.e.end()),x.e.end());x.p.push_back(x.e.size());
            };
            trim(hop);trim(edges);
        }
    }
};
struct Tile{W bits,temp;size_t w=0;};
struct Tiled{
    const Classes &a; size_t rows,cols,w_max,scratch_bytes;
    I stripe;
    Tile tile;
    Tiled(const Classes&a,Caps cap):a(a),rows(a.repS.size()),cols(a.repT.size()){
        // Two layers at most, max stride multiple of 256 except the last tile.
        size_t cp=(cap.scratch/(2*rows*8))/4*256;
        if(cp<256&&cols>64*(cap.scratch/(2*rows*8)))throw Limit("the minimum tile exceeds scratch cap");
        require(cap.stripe>=256&&!(cap.stripe%256),"bad stripe width");
        stripe=cp?std::min<size_t>({packed(cols,256)*256,cap.stripe,cp}):cols;
        w_max=packed(stripe,64);scratch_bytes=2*rows*w_max*8;
        if(scratch_bytes>cap.scratch)throw Limit("tile scratch cap");
        tile.bits.reserve(rows*w_max);tile.temp.reserve(rows*w_max);
    }
    void compute(I begin,I end){
        size_t w=packed(end-begin,64);tile.w=w;
        tile.bits.assign(rows*w,0);tile.temp.resize(rows*w);
        for(size_t u=0;u<rows;++u){
            auto p=a.edges.e.begin()+a.edges.p[u],q=a.edges.e.begin()+a.edges.p[u+1];
            // Source classes do not depend on this tile. Only terminal targets do.
            p=std::lower_bound(p,q,begin);
            for(;p<q&&*p<end;++p){I t=*p-begin;tile.bits[u*w+(t>>6)]|=U(1)<<(t&63);}
        }
        for(I k=2;k<=a.g.k;++k){
            std::copy(tile.bits.begin(),tile.bits.end(),tile.temp.begin());
            for(size_t u=0;u<rows;++u){
                U *out=tile.temp.data()+size_t(u)*w;
                for(I j=a.hop.p[u];j<a.hop.p[u+1];++j){
                    const U* r=tile.bits.data()+a.hop.e[j]*w;
                    for(size_t b=0;b<w;++b)out[b]|=r[b];
                }
            }
            tile.bits.swap(tile.temp);
        }
    }
};
struct Budget{
    size_t limit,charged=0;
    explicit Budget(size_t max):limit(max){}
    void add(size_t n){if(n>limit-charged)throw Limit("materialized output floor exceeds index cap");charged+=n;}
};
template<class KEY_UNIT>
struct ExactCons{
    // Hash only selects a candidate chain, never determines equality.
    std::unordered_map<size_t,I> heads;
    std::vector<KEY_UNIT> data;V next;
    const size_t width;
    explicit ExactCons(size_t width):width(width){}
    size_t size()const{return next.size();}
    bool get(const KEY_UNIT* x,I &result){
        std::string_view v(reinterpret_cast<const char*>(x),sizeof(KEY_UNIT)*width);
        size_t hv=std::hash<std::string_view>{}(v);
        auto entry=heads.find(hv);
        I p=entry==heads.end()?UINT32_MAX:entry->second;
        while(p!=UINT32_MAX){
            if(!std::memcmp(data.data()+size_t(p)*width,x,sizeof(KEY_UNIT)*width)){result=p;return false;}
            p=next[p];
        }
        require(next.size()<UINT32_MAX,"dictionary ID overflow");
        I here=next.size();
        if(entry==heads.end()){heads.emplace(hv,here);next.push_back(UINT32_MAX);}
        else{next.push_back(entry->second);entry->second=here;}
        result=here;return true;
    }
    void append(const KEY_UNIT* x){data.insert(data.end(),x,x+width);}
};
struct BSBI{
    std::string format,groups;bool dedup;
    V src,tgt,desc,dict32,csr32;
    std::vector<uint16_t> dict16,csr16;
    W dense,blocks;
    B payload;
    I srcClasses=0,tgtClasses=0,resultRows=0,resultCols=0,blockCount=0;
    I stride=0,stripe=0,tiles_pass1=0,tiles_pass2=0;
    size_t scratch=0,projected_dense=0;double classification_seconds=0,refine_seconds=0,encode_seconds=0;
    BSBI(const Graph&g,std::string format,std::string groups,bool dedup,Caps cap):
         format(std::move(format)),groups(std::move(groups)),dedup(dedup){
        const bool dict=this->format=="bsbi-dict", inlinebits=this->format=="bsbi-inline", sparse=this->format=="bsbi-sparse16", dt=!dict&&!inlinebits&&!sparse;
        auto time=stamp();Classes a(g,this->groups);
        classification_seconds=sec(time);
        srcClasses=a.repS.size();tgtClasses=a.repT.size();
        size_t projected_words=size_t(srcClasses)*packed(tgtClasses,64);
        projected_dense=8*projected_words; // comparison value, intentionally not allocated
        Tiled tile(a,cap);scratch=tile.scratch_bytes;stripe=tile.stripe;
        Budget out(cap.index);out.add(2ull*g.n*4);
        V perm(srcClasses),endp{srcClasses};std::iota(perm.begin(),perm.end(),0);
        // Refine exact prefix equivalence. Equal groups never merge again: once
        // two rows differ in any target tile, they are distinct forever.
        time=stamp();
        if(dedup)for(I l=0;l<tgtClasses;){
            I r=std::min(tgtClasses,l+stripe);
            tile.compute(l,r);++tiles_pass1;
            size_t w=tile.tile.w;
            auto cmp=[&](I i,I j){return std::memcmp(tile.tile.bits.data()+i*w,tile.tile.bits.data()+j*w,8*w);};
            V refined;refined.reserve(perm.size());I prev=0;
            for(I ne:endp){
                if(ne-prev>1){
                    std::sort(perm.begin()+prev,perm.begin()+ne,[&](I i,I j){int c=cmp(i,j);return c?c<0:i<j;});
                    for(I j=prev+1;j<ne;++j)if(cmp(perm[j-1],perm[j]))refined.push_back(j);
                }
                refined.push_back(ne);prev=ne;
            }
            endp.swap(refined);
            if(endp.size()==perm.size())break;
            l=r;
        }else{endp.resize(srcClasses);std::iota(endp.begin(),endp.end(),1);}
        V reps,row_id(srcClasses);reps.reserve(endp.size());I j=0;
        for(I end:endp){
            I rid=reps.size();reps.push_back(perm[j]);
            for(;j<end;++j)row_id[perm[j]]=rid;
        }
        resultRows=reps.size();resultCols=tgtClasses;
        src.reserve(g.n);for(I id:a.s)src.push_back(row_id[id]);
        refine_seconds=sec(time);time=stamp();
        if(dt){
            stride=packed(tgtClasses,64);
            out.add(size_t(resultRows)*stride*8);dense.resize(size_t(resultRows)*stride);
        }else if(inlinebits){
            stride=packed(tgtClasses,256);
            out.add(size_t(resultRows)*stride*4);desc.resize(size_t(resultRows)*stride);
        }else stride=packed(resultRows,1024);
        ExactCons<U> db(16);ExactCons<I> dc(std::max<I>(1,stride));
        const bool sparse16=sparse&&tgtClasses<=65536;
        std::vector<std::vector<uint16_t>> staged16;
        std::vector<V> staged32;
        if(sparse){
            out.add(4ull*(resultRows+1));
            if(sparse16)staged16.resize(resultRows);else staged32.resize(resultRows);
        }
        V cols(tgtClasses),ids(stride);
        for(I l=0;l<tgtClasses;){
            I r=std::min(tgtClasses,l+stripe);
            if(!(tiles_pass1==1&&l==0&&r==tgtClasses))tile.compute(l,r);
            ++tiles_pass2;size_t w=tile.tile.w;
            if(dt){
                for(I u=0;u<resultRows;++u)std::memcpy(dense.data()+size_t(u)*stride+l/64,tile.tile.bits.data()+size_t(reps[u])*w,w*8);
            }else if(inlinebits){
                I n=(r-l+255)/256;
                for(I u=0;u<resultRows;++u){
                    const U *row=tile.tile.bits.data()+size_t(reps[u])*w;
                    for(I b=0;b<n;++b){
                        std::array<U,4> ll{};I ct=0;
                        for(I i=0;i<4&&b*4+i<w;++i){ll[i]=row[b*4+i];ct+=__builtin_popcountll(ll[i]);}
                        auto &label=desc[size_t(u)*stride+l/256+b];
                        if(!ct)continue;
                        if(ct>=32||payload.size()>=(1u<<26)){
                            if(payload.size()>0x7fffffffu-32)throw Limit("inline payload offset");
                            label=0x80000000u|I(payload.size());out.add(32);
                            const auto * p=reinterpret_cast<const uint8_t*>(ll.data());payload.insert(payload.end(),p,p+32);
                        }else{
                            uint8_t v[32]{};I z=0;
                            for(I word=0;word<4;++word)for(U x=ll[word];x;x&=x-1)v[z++]=word*64+__builtin_ctzll(x);
                            if(ct<=3)label=0x04000000u|(I(v[0])<<16)|(I(v[ct-1])<<8)|v[ct/2];
                            else{label=(ct<<26)|I(payload.size());out.add(ct);payload.insert(payload.end(),v,v+ct);}
                        }
                    }
                }
            }else if(sparse){
                for(I u=0;u<resultRows;++u){
                    const U *row=tile.tile.bits.data()+size_t(reps[u])*w;
                    for(I j=0;j<w;++j)for(U v=row[j];v;v&=v-1){
                        I t=l+j*64+__builtin_ctzll(v);
                        if(sparse16){out.add(2);staged16[u].push_back(t);}
                        else{out.add(4);staged32[u].push_back(t);}
                    }
                }
            }else{
                W trans(size_t(r-l)*stride*16);
                for(I u=0;u<resultRows;++u){
                    const U* row=tile.tile.bits.data()+size_t(reps[u])*w;
                    for(size_t j=0;j<w;++j)for(U v=row[j];v;v&=v-1){
                        I t=j*64+__builtin_ctzll(v);
                        trans[(size_t(t)*stride)*16+(u>>6)]|=U(1)<<(u&63);
                    }
                }
                for(I t=l;t<r;++t){
                    const U* part=trans.data()+size_t(t-l)*stride*16;
                    for(I j=0;j<stride;++j){
                        const U* block=part+j*16;
                        if(db.get(block,ids[j])){out.add(128);db.append(block);}
                    }
                    // Charge uint32 descriptors as the safe staging format.
                    if(dc.get(ids.data(),cols[t])){out.add(size_t(stride)*4);dc.append(ids.data());}
                }
            }
            l=r;
        }
        if(dict){
            blockCount=db.size();resultCols=dc.size();blocks.swap(db.data);
            if(blockCount<=65536)dict16.assign(dc.data.begin(),dc.data.end());
            else dict32.swap(dc.data);
            tgt.reserve(g.n);for(I id:a.t)tgt.push_back(cols[id]);
        }else tgt=std::move(a.t);
        if(sparse){
            desc.reserve(resultRows+1);desc.push_back(0);
            auto append=[&](auto&staged,auto&packed){
                size_t sum=0;for(auto &r:staged){sum+=r.size();if(sum>UINT32_MAX)throw Limit("CSR offset overflow");}
                packed.reserve(sum);
                for(auto &r:staged){packed.insert(packed.end(),r.begin(),r.end());desc.push_back(packed.size());}
            };
            if(sparse16)append(staged16,csr16);else append(staged32,csr32);
        }
        encode_seconds=sec(time);
    }
    size_t bytes()const{
        return 4*(src.size()+tgt.size()+desc.size()+dict32.size()+csr32.size())+2*(dict16.size()+csr16.size())+8*(dense.size()+blocks.size())+payload.size();
    }
    template<int FORMAT> bool query(I s,I t)const{
        if(s==t)return true;
        I a=src[s],b=tgt[t];
        if constexpr(FORMAT==0)return(dense[size_t(a)*stride+b/64]>>(b&63))&1;
        if constexpr(FORMAT==2){
            size_t p=size_t(b)*stride+(a>>10);I h=dict16.empty()?dict32[p]:dict16[p];
            return(blocks[size_t(h)*16+((a>>6)&15)]>>(a&63))&1;
        }
        if constexpr(FORMAT==3){
            auto exists=[&](const auto&v){
                if(desc[a]==desc[a+1])return false;
                auto lo=v.begin()+desc[a],hi=v.begin()+desc[a+1];
                auto q=std::lower_bound(lo,hi,b);
                return q!=hi&&*q==b;
            };
            return !csr32.empty()?exists(csr32):exists(csr16);
        }
        I x=desc[size_t(a)*stride+(b>>8)];uint8_t z=b;
        if(!x)return false;
        if(x&0x80000000u)return(payload[(x&0x7fffffffu)+(z>>3)]>>(z&7))&1;
        if((x>>26)==1)return z==uint8_t(x)||z==uint8_t(x>>8)||z==uint8_t(x>>16);
        return std::memchr(payload.data()+(x&0x03ffffffu),z,x>>26)!=nullptr;
    }
};


using Qs=std::vector<Query>;
Qs queries(const Graph&g){
    I n;read(&n,1);require(n<=2000000,"too many queries");Qs q(n);read(q.data(),n);
    for(auto [s,t,l]:q)require(s<g.n&&t<g.n&&l<=1,"invalid archived query");
    return q;
}
U key(I s,I t){return U(s)<<32|t;}
void emit_queries(const Qs &q){
    I n=q.size();std::fwrite(&n,sizeof(n),1,stdout);std::fwrite(q.data(),sizeof(Query),q.size(),stdout);
}
void generate_frontier(const Graph&g,unsigned seed,I count){
    auto frozen=queries(g);std::unordered_set<U> old;old.reserve(frozen.size());
    for(auto [s,t,l]:frozen)old.insert(key(s,t));
    V src;for(I i=0;i<g.n;++i)if(!g.a.empty(i))src.push_back(i);
    std::mt19937 rng(seed);std::shuffle(src.begin(),src.end(),rng);
    LevelBFS bfs(g.a);V p,n;Qs yes,no;
    for(I s:src){
        p.clear();n.clear();
        bfs.visit(s,g.k+1,[&](I t,I d){
            if(d==g.k&&yes.size()<count/2&&!old.count(key(s,t)))p.push_back(t);
            if(d==g.k+1&&no.size()<count/2&&!old.count(key(s,t)))n.push_back(t);
            return false;
        });
        auto take=[&](V&v,Qs&out,bool l){
            for(size_t j=0;j<std::min<size_t>(8,v.size())&&out.size()<count/2;++j){
                size_t sel=std::uniform_int_distribution<size_t>(j,v.size()-1)(rng);std::swap(v[j],v[sel]);
                out.push_back({s,v[j],l});
            }
        };
        take(p,yes,true);take(n,no,false);
        if(yes.size()+no.size()==count)break;
    }
    // Remain balanced on very short-diameter graphs; report the actual count.
    size_t num=std::min(yes.size(),no.size());yes.resize(num);
    yes.insert(yes.end(),no.begin(),no.begin()+num);
    std::shuffle(yes.begin(),yes.end(),rng);emit_queries(yes);
}
void label_pairs(const Graph&g){
    // Queries sorted only for oracle construction, not for the measured stream.
    auto qs=queries(g);V ord(qs.size());std::iota(ord.begin(),ord.end(),0);
    std::sort(ord.begin(),ord.end(),[&](I x,I y){return qs[x][0]<qs[y][0];});
    LevelBFS bfs(g.a);V reached(g.n);I token=0;size_t j=0;
    while(j<ord.size()){
        I s=qs[ord[j]][0];++token;
        bfs.visit(s,g.k,[&](I t,I){reached[t]=token;return false;});
        do{auto &q=qs[ord[j++]];q[2]=(reached[q[1]]==token);}while(j<ord.size()&&qs[ord[j]][0]==s);
    }
    emit_queries(qs);
}
struct Opt{
    std::string mode,groups="both";bool dedup=true,verify=false;Caps cap;
    unsigned seed=7919;I samples=10000;int core=3;
    Opt(int argc,char**argv){
        require(argc>=2,"mode missing");mode=argv[1];
        for(int i=2;i<argc;++i){
            std::string k=argv[i];
            if(k=="--no-dedup"){dedup=false;continue;}
            if(k=="--verify-only"){verify=true;continue;}
            require(i+1<argc,"option needs a value");std::string v=argv[++i];
            if(k=="--groups"){require(v=="both"||v=="none"||v=="out"||v=="in","invalid grouping");groups=v;continue;}
            size_t n=std::stoull(v);require(n<=10000000,"option too large");
            if(k=="--stripe")cap.stripe=n;
            else if(k=="--scratch-mib")cap.scratch=n*(1ull<<20);
            else if(k=="--index-mib")cap.index=n*(1ull<<20);
            else if(k=="--seed")seed=n;
            else if(k=="--samples")samples=n;
            else if(k=="--core")core=n;
            else throw std::runtime_error("unknown flag "+k);
        }
    }
};
int pin(int c){
    cpu_set_t allowed;CPU_ZERO(&allowed);if(sched_getaffinity(0,sizeof(allowed),&allowed))return -1;
    if(c<0||c>=CPU_SETSIZE||!CPU_ISSET(c,&allowed)){for(c=0;c<CPU_SETSIZE&&!CPU_ISSET(c,&allowed);++c);}
    if(c==CPU_SETSIZE)return -1;
    cpu_set_t mask;CPU_ZERO(&mask);CPU_SET(c,&mask);return sched_setaffinity(0,sizeof(mask),&mask)?-1:c;
}
struct Meta{size_t payload=0,graph_bytes=0,peak=0,scratch=0,projected=0;double build=0;int cpu=-1;
    I ss=0,ts=0,row=0,col=0,blocks=0,stripe=0,pass1=0,pass2=0;double classify=0,refine=0,encode=0;};
template<class F,class Profile>
int measured(const Graph&g,const Opt&o,Meta m,F f,Profile profile){
    const Qs arc=queries(g),uniform=queries(g),frontier=queries(g),extra=queries(g);
    std::array<const Qs*,4> sets{&arc,&uniform,&frontier,&extra};
    std::array<U,4> errors{},probes{};U checksum=0;I first_mismatch=UINT32_MAX;
    for(I s=0;s<sets.size();++s)for(I j=0;j<sets[s]->size();++j){
        auto x=(*sets[s])[j];auto z=f(x[0],x[1]);bool wrong=z!=bool(x[2]);
        if(wrong&&first_mismatch==UINT32_MAX)first_mismatch=j;
        errors[s]+=wrong;checksum+=z;probes[s]+=profile(x[0],x[1]);
    }
    std::printf("{\"status\":\"%s\",\"mode\":\"%s\",\"index_bytes\":%zu,\"build_seconds\":%.7f,"
      "\"peak_rss_bytes\":%zu,\"graph_bytes\":%zu,\"pinned_cpu\":%d,\"tile_layers_bytes\":%zu,"
      "\"raw_dense_payload_bytes\":%zu,\"groups\":\"%s\",\"source_classes\":%u,\"target_classes\":%u,"
      "\"result_rows\":%u,\"result_cols\":%u,\"dict_blocks\":%u,\"stripe_targets\":%u,\"pass1_tiles\":%u,\"pass2_tiles\":%u,"
      "\"classify_s\":%.7f,\"refine_s\":%.7f,\"encode_s\":%.7f,\"checked\":[%zu,%zu,%zu,%zu],\"errors\":[%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 "],\"probes\":[%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 "]",
      first_mismatch==UINT32_MAX?"ok":"mismatch",o.mode.c_str(),m.payload,m.build,m.peak,m.graph_bytes,m.cpu,m.scratch,m.projected,o.groups.c_str(),m.ss,m.ts,m.row,m.col,m.blocks,m.stripe,
      m.pass1,m.pass2,m.classify,m.refine,m.encode,arc.size(),uniform.size(),frontier.size(),extra.size(),
      errors[0],errors[1],errors[2],errors[3],probes[0],probes[1],probes[2],probes[3]);
    if(first_mismatch!=UINT32_MAX){std::printf(",\"first_mismatch\":%u}\n",first_mismatch);return 3;}
    if(!o.verify){
        std::mt19937 rng(o.seed);
        Qs mix=arc;std::shuffle(mix.begin(),mix.end(),rng);
        auto swept=frontier;std::shuffle(swept.begin(),swept.end(),rng);
        B out(std::max({arc.size(),uniform.size(),frontier.size(),size_t(1)}));
        auto batch=[&](const Query*q,size_t n){
            U v=0;
            for(size_t i=0;i<n;++i){bool b=f(q[i][0],q[i][1]);out[i]=b;v+=b;}
            asm volatile("" : : "g"(out.data()) : "memory");
            return v;
        };
        auto time=[&](const Query*q,size_t n,int it){
            auto t=stamp();U seed=0;for(int i=0;i<it;++i)seed+=batch(q,n);
            double e=sec(t)*1e9/(n*it);checksum+=seed;return e;
        };
        std::vector<double> sweep;
        for(size_t j=0;j<swept.size();j+=256)sweep.push_back(time(swept.data()+j,std::min<size_t>(256,swept.size()-j),1));
        struct Batch{std::string name;const Query *p;size_t n;std::vector<double> times;};
        std::vector<Batch> work;
        if(arc.size()==30000)for(size_t i=0;i<6;++i)work.push_back({"hot_"+std::to_string(i),arc.data()+i*5000,5000,{}});
        if(!mix.empty())work.push_back({"shuffled_archive",mix.data(),mix.size(),{}});
        if(!uniform.empty())work.push_back({"heldout_uniform",uniform.data(),uniform.size(),{}});
        if(!frontier.empty())work.push_back({"heldout_frontier",frontier.data(),frontier.size(),{}});
        V order(work.size());std::iota(order.begin(),order.end(),0);
        for(int rep=0;rep<11;++rep){
            std::shuffle(order.begin(),order.end(),rng);
            for(I i:order){
                auto &w=work[i];checksum+=batch(w.p,w.n);
                int it=std::max<size_t>(1,std::min<size_t>(64,180000/w.n));
                if(o.mode=="bfs-oracle")it=1;
                w.times.push_back(time(w.p,w.n,it));
            }
        }
        std::printf(",\"ns_per_query_rounds\":{");
        for(I i=0;i<work.size();++i){
            std::printf("%s\"%s\":",i?",":"",work[i].name.c_str());emit_array(work[i].times);
        }
        std::printf("},\"frontier_once_chunk_ns\":");emit_array(sweep);
    }
    std::printf(",\"checksum\":%" PRIu64 "}\n",checksum);
    return 0;
}
bool selftest(){
    U graphs=0,checked=0;Caps cap;cap.scratch=1<<20;cap.index=4<<20;cap.stripe=256;
    std::vector<std::pair<I,I>> e;
    auto test=[&](Graph&g,bool baseline){
        LevelBFS oracle(g.a);BSBI a(g,"bsbi-dense","both",true,cap),b(g,"bsbi-inline","both",true,cap),c(g,"bsbi-dict","both",true,cap),d(g,"bsbi-sparse16","both",true,cap);
        std::unique_ptr<Core> core,hyb,jd;
        if(baseline){core=std::make_unique<Core>(g,"k-dominance");hyb=std::make_unique<Core>(g,"k-hybrid16");jd=std::make_unique<Core>(g,"k-dominance-join");}
        for(I s=0;s<g.n;++s)for(I t=0;t<g.n;++t){
            auto gt=oracle.reach(s,t,g.k);
            require(a.query<0>(s,t)==gt&&b.query<1>(s,t)==gt&&c.query<2>(s,t)==gt&&d.query<3>(s,t)==gt,"tiny oracle disagreement");
            if(baseline)require(core->query(s,t)==gt&&hyb->query(s,t)==gt&&jd->query(s,t)==gt,"baseline oracle disagreement");
            ++checked;
        }
        ++graphs;
    };
    for(I mask=0;mask<(1u<<12);++mask)for(I k=1;k<=4;++k){
        e.clear();I j=0;
        for(I i=0;i<4;++i)for(I v=0;v<4;++v)if(i!=v&&(mask&(1u<<j++)))e.emplace_back(i,v);
        auto g=Graph::make(4,k,e);test(g,k>=2);
    }
    std::mt19937 rng(1799);
    // 513/1051 cover 256-target and 1024-source container/tile tails.
    for(I n: {513,1051})for(I k:{2,4}){
        e.clear();for(I i=0;i<n;++i){
            e.emplace_back(i,(i+1)%n);for(I j=0;j<2;++j)e.emplace_back(i,rng()%n);
            if(i%7==0)e.emplace_back(i,i);
        }
        auto g=Graph::make(n,k,e);test(g,true);
    }
    std::printf("{\"graph_k_instances\":%" PRIu64 ",\"query_instances\":%" PRIu64 ",\"errors\":0}\n",graphs,checked);
    return true;
}
int main(int argc,char**argv){
    try{
        Opt o(argc,argv);if(o.mode=="selftest")return selftest()?0:3;
        Graph g;g.input();int cpu=pin(o.core);
        if(o.mode=="generate-frontier"){generate_frontier(g,o.seed,o.samples);return 0;}
        if(o.mode=="label-pairs"){label_pairs(g);return 0;}
        Meta m;m.cpu=cpu;m.graph_bytes=g.bytes();auto t=stamp();
        auto voidprobes=[](I,I){return U(0);};
        if(o.mode=="bfs-oracle"){
            LevelBFS algo(g.a);m.payload=g.a.bytes();m.build=sec(t);m.peak=peak_rss();
            return measured(g,o,m,[&](I s,I t){return algo.reach(s,t,g.k);},voidprobes);
        }
        if(o.mode.rfind("k-",0)==0){
            require(o.mode=="k-hybrid"||o.mode=="k-hybrid16"||o.mode=="k-join"||
              o.mode=="k-dominance"||o.mode=="k-dominance16"||o.mode=="k-dominance-join"||o.mode=="k-dense"||o.mode=="k-dense-dominance","invalid K-Reach mode");
            Core a(g,o.mode);m.payload=a.bytes();m.build=sec(t);m.peak=peak_rss();
            return measured(g,o,m,[&](I s,I t){return a.query(s,t);},[&](I s,I t){U ct=0;a.query<true>(s,t,&ct);return ct;});
        }
        require(o.mode=="bsbi-dense"||o.mode=="bsbi-inline"||o.mode=="bsbi-dict"||o.mode=="bsbi-sparse16","mode invalid");
        try{
            BSBI a(g,o.mode,o.groups,o.dedup,o.cap);m.payload=a.bytes();m.build=sec(t);m.peak=peak_rss();
            m.scratch=a.scratch;m.projected=a.projected_dense;m.ss=a.srcClasses;m.ts=a.tgtClasses;m.row=a.resultRows;m.col=a.resultCols;
            m.blocks=a.blockCount;m.stripe=a.stripe;m.pass1=a.tiles_pass1;m.pass2=a.tiles_pass2;
            m.classify=a.classification_seconds;m.refine=a.refine_seconds;m.encode=a.encode_seconds;
            if(o.mode=="bsbi-dense")return measured(g,o,m,[&](I s,I t){return a.query<0>(s,t);},voidprobes);
            if(o.mode=="bsbi-sparse16")return measured(g,o,m,[&](I s,I t){return a.query<3>(s,t);},voidprobes);
            if(o.mode=="bsbi-inline")return measured(g,o,m,[&](I s,I t){return a.query<1>(s,t);},voidprobes);
            return measured(g,o,m,[&](I s,I t){return a.query<2>(s,t);},voidprobes);
        }catch(const Limit&e){
            std::printf("{\"status\":\"budget_rejected\",\"mode\":\"%s\",\"why\":\"%s\",\"build_seconds\":%.7f,\"peak_rss_bytes\":%zu}\n",o.mode.c_str(),e.what(),sec(t),peak_rss());return 0;
        }
    }catch(const std::exception&e){std::fprintf(stderr,"%s\n",e.what());return 2;}
}
