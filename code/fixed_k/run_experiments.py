#!/usr/bin/env python3
"""Offline fixed-k benchmark, for the archived graghData datasets (no network)."""
import argparse
from collections import deque
import gzip
from hashlib import sha256
from io import BytesIO
import json
import math
from pathlib import Path
import platform
import re
import statistics as st
import subprocess

import numpy as np

NAMES=['wiki-Vote','p2p-Gnutella31','email-EuAll']
REF='f2a1e7b2eda3150d60269b898784b30de37af834'
EDGE=['ba1bb3d6376c92aab151f83a573090effa5671d3e38c169059f2903a62d73104',
      '404fe43b49543be179bc51650772b490597cc8cf1c05ab3e4cb65562726aa084',
      'cf353929cc5d8ab55979292fbde642076bdeb5cda3327bccdda5e486940f49b3']
COVER=['2fd9c7ac99f218c05308c9668d7d0d279c0cfbffc158d8bebf377ced9debc85e',
       '8a29e776f9f4cd84bc40d636af60fdeb1f88632c22efff6b0c385059ea8f5dd5',
       'd4b2aa7a0109c02edfb3c810dc7e59432ed4661c918a6243e7c046827f83907b']
ARCHIVED=[(2039347,2110595,53466,40588),(23361060,24104508,42147,42105),(33003834,36425818,37423,36271)]
KS=[4,2,6]
BASE=['k-hybrid','k-dominance','k-join','k-hybrid16','k-dominance16','k-dense','k-dense-dominance']
BASE_SECONDARY=['k-hybrid','k-dominance','k-hybrid16','k-dense']
BSBI=['bsbi-dense','bsbi-inline','bsbi-dict','bsbi-sparse16']
PARTS=['archive','heldout_uniform','heldout_frontier','corner']

def encode(a):return np.asarray(a,dtype='<u4').tobytes()
def sha(b):return sha256(b).hexdigest()
def csr(n,e):
    a,b=e.T
    order=np.lexsort((b,a))
    return np.r_[0,np.cumsum(np.bincount(a,minlength=n))].astype(np.uint32),b[order]

def load(read,i):
    n=NAMES[i]; f=f'data/raw/{n}.txt.gz'; z=read(f); raw=np.loadtxt(BytesIO(gzip.decompress(z)),dtype=np.int64)
    nodes,inv=np.unique(raw,return_inverse=True)
    e=inv.reshape(-1,2);e=e[e[:,0]!=e[:,1]].astype(np.uint32)
    if sha(encode(e))!=EDGE[i]:raise ValueError(f'wrong normalized input edge order: {n}')
    edges=np.unique(e,axis=0)
    with np.load(BytesIO(read(f'data/results/kreach/{n}/cover.npz')),allow_pickle=False) as pack:
        rank=pack['rank']
    if sha(encode(rank))!=COVER[i]:raise ValueError(f'wrong archived cover: {n}')
    q={}; manifests={}
    for k in KS:
        batch=[]; trace=[]
        for kind in ['balanced','uniform']:
            for seed in [17,29,43]:
                f0=f'data/results/kreach/{n}/k-{k}/{kind}-{seed}-queries.npz'
                raw0=read(f0)
                with np.load(BytesIO(raw0),allow_pickle=False) as pack:
                    inp=pack['queries']; ans=pack['answers']
                    if len(inp)!=5000 or not np.all(inp[:,2]==k):raise ValueError(f'unexpected query file: {f0}')
                    points=np.column_stack((inp[:,:2],ans)).astype(np.uint32)
                batch.append(points)
                trace.append(dict(path=f0,sha256=sha(raw0),distinct_sources=int(np.unique(points[:,0]).size),positives=int(ans.sum())))
        q[k]=np.vstack(batch);manifests[k]=trace
    return assemble(n,len(nodes),edges,rank,q,manifests,
        dict(input_path=f,raw_sha256=sha(z),normalized_edge_sha256=EDGE[i],cover_sha256=COVER[i],
             self_loops_removed=len(raw)-len(e),parallel_edges_removed=len(e)-len(edges),kind='SNAP directed'))

def assemble(name,n,edges,rank,q,qmeta,meta):
    p,a=csr(n,edges);r,b=csr(n,edges[:,::-1])
    info=meta | dict(n=n,m=len(edges),cover=int((rank>=0).sum()),
                     active_sources=int((np.diff(p)>0).sum()),active_targets=int((np.diff(r)>0).sum()))
    return dict(name=name,info=info,csr=(p,a,r,b,rank),q=q,qmeta=qmeta)

def synthetic(n):
    ids=np.arange(n,dtype=np.uint32)
    e=np.column_stack((np.repeat(ids,3),((ids[:,None]+np.array([1,33,177],dtype=np.uint32))%n).ravel()))
    picked=np.zeros(n,bool)
    for s,t in e:
        if not picked[s] and not picked[t]:picked[s]=picked[t]=True
    rank=np.full(n,-1,np.int32);rank[picked]=np.arange(picked.sum())
    return assemble(f'circulant-{n}',n,e,rank,{}, {},
                    dict(kind='connected synthetic circulant; three outgoing arcs +1,+33,+177 mod n',
                         normalized_edge_sha256=sha(encode(e)),cover_sha256=sha(encode(rank))))

def graph_input(d,k):
    return b''.join(encode(x) for x in [[0x46584b31,d['info']['n'],d['info']['m'],k],*d['csr']])
def q_input(q):return encode([len(q)])+encode(q)
def invoke(binary,mode,body,args):
    p=subprocess.run([str(binary),mode,*args],input=body,capture_output=True)
    if p.returncode:raise RuntimeError(f'{mode} exited {p.returncode}: {p.stderr.decode()} {p.stdout.decode()}')
    return p.stdout

def corpus(d,k,opt,binary,i):
    gb=graph_input(d,k); n=d['info']['n']
    arc=d['q'].get(k,np.empty((0,3),np.uint32))
    orig=np.unique(np.vstack(list(d['q'].values()))[:,:2],axis=0) if d['q'] else np.empty((0,2),np.uint32)
    old={int(s)<<32|int(t) for s,t in orig}
    frozen=np.column_stack((orig,np.zeros(len(orig),np.uint32)))
    seed=opt.seed+7901*i+13*k
    rng=np.random.default_rng(seed+1)
    def oracle(m,x):
        r=invoke(binary,m,gb+q_input(x),['--seed',str(seed),'--core',str(opt.core),'--samples',str(opt.holdout)])
        cnt,=np.frombuffer(r,dtype='<u4',count=1)
        return np.frombuffer(r,dtype='<u4',offset=4).reshape(int(cnt),3).copy()
    hard=oracle('generate-frontier',frozen)
    seen_hard={int(s)<<32|int(t) for s,t,_ in hard}
    assert not seen_hard & old and len(hard)==len(seen_hard) and len(hard)>0 and hard[:,2].sum()*2==len(hard)
    p,a,r,_,_=d['csr']; src=np.flatnonzero(np.diff(p)>0);tgt=np.flatnonzero(np.diff(r)>0)
    forb=old|seen_hard;new=[]
    while len(new)<opt.holdout:
        for s,t in zip(rng.choice(src,2*opt.holdout),rng.choice(tgt,2*opt.holdout)):
            u=int(s)<<32|int(t)
            if s!=t and u not in forb:
                forb.add(u);new.append((s,t,0))
                if len(new)==opt.holdout:break
    uni=oracle('label-pairs',new)
    z=rng.choice(n,min(n,128),replace=False)
    corner=np.column_stack((z,z,np.ones(len(z),np.uint32)))
    def truth(s,t):
        if s==t:return True
        work=deque([(s,0)]); seen={s}
        while work:
            u,h=work.popleft()
            if h==k:continue
            for v in a[p[u]:p[u+1]].tolist():
                if v==t:return True
                if v not in seen:seen.add(v);work.append((v,h+1))
        return False
    groups=[arc,uni,hard,corner];result={}
    for name,q in zip(PARTS,groups):
        idx=np.concatenate([rng.choice(e,min(len(e),12),replace=False) for e in
                            [np.flatnonzero(q[:,2]==0),np.flatnonzero(q[:,2]==1)]])
        assert all(truth(int(q[j,0]),int(q[j,1]))==bool(q[j,2]) for j in idx)
        result[name]=dict(instances=len(q),unique_pairs=len(np.unique(q[:,:2],axis=0)),positives=int(q[:,2].sum()),
                          diagonal=int((q[:,0]==q[:,1]).sum()),triples_le_u32_sha256=sha(encode(q)),python_oracle_checks=len(idx))
    result['archive']['inputs']=d['qmeta'].get(k,[])
    result['heldout_uniform']['excluded_pair_overlap']=0
    result['heldout_frontier'].update(excluded_pair_overlap=0,selection='d=k vs d=k+1; <=8 per source per side, unique directed pairs')
    return gb+b''.join(q_input(q) for q in groups),result

def parsers():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--repo',type=Path,required=True);p.add_argument('--bin',type=Path,required=True)
    p.add_argument('--output',type=Path,required=True)
    p.add_argument('--k',type=int,nargs='+',default=KS,choices=KS)
    p.add_argument('--repeats',type=int,default=3)
    p.add_argument('--holdout',type=int,default=10000)
    p.add_argument('--core',type=int,default=3)
    p.add_argument('--seed',type=int,default=101981)
    p.add_argument('--synthetic-n',type=int,default=65537)
    p.add_argument('--only',choices=NAMES)
    p.add_argument('--no-synthetic',action='store_true')
    p.add_argument('--verify-only',action='store_true')
    return p

def grouped(raw):
    by={}
    for v in raw:by.setdefault((v['dataset'],v['k'],v['variant']),[]).append(v)
    rows=[]
    for (d,k,mode),z in by.items():
        a=z[0];avg=lambda key:st.median(v[key] for v in z)
        assert all(v['status']==a['status'] for v in z)
        build=dict(seconds=avg('build_seconds'),peak_rss_bytes=max(v['peak_rss_bytes'] for v in z),
                   median_peak_rss_bytes=avg('peak_rss_bytes'),
                   scope='child VmHWM after index build, including input graph and common maps, before query loading')
        args=a['options']; mib=1<<20
        def flag(key,default):return int(args[args.index(key)+1]) if key in args else default
        row=dict(dataset=d,k=k,variant=mode,status=a['status'],build=build,process_repeats=len(z),options=args)
        if a['mode'].startswith('bsbi-'):
            row['guard']=dict(tile_layer_cap_bytes=flag('--scratch-mib',32)*mib,
                              index_payload_charge_cap_bytes=flag('--index-mib',256)*mib,
                              scope='exact staged charges before allocating a descriptor/payload, Dict uses 32-bit charge even if final width narrows; not an RSS cap')
        if a['status']!='ok':
            rows.append(row|dict(reason=a['why']));continue
        keys=['index_bytes','graph_bytes','tile_layers_bytes','raw_dense_payload_bytes','stripe_targets','pass1_tiles','pass2_tiles']
        build.update({key:a[key] for key in keys})
        for name in ['classify_s','refine_s','encode_s']:build[name]=avg(name)
        row['sizes']={key:a[key] for key in ['source_classes','target_classes','result_rows','result_cols','dict_blocks']}
        row['sizes']['includes_empty_class']=True
        per={name:dict(checked=a['checked'][j],errors=max(v['errors'][j] for v in z),point_lookup_model=a['probes'][j])
             for j,name in enumerate(PARTS)}
        row['correctness']=dict(by_workload=per,checked=sum(a['checked']),errors=sum(a['errors']),
                                oracle='archived full BFS; new level-frontier BFS; independently spot-checked by Python deque')
        q={}
        if 'ns_per_query_rounds' in a:
            m={w:st.median(st.median(v['ns_per_query_rounds'][w]) for v in z) for w in a['ns_per_query_rounds']}
            if 'hot_0' in m:
                q.update(hot_5k_ns=st.mean(m[f'hot_{j}'] for j in range(6)),
                         hot_5k_balanced_ns=st.mean(m[f'hot_{j}'] for j in range(3)),
                         hot_5k_uniform_ns=st.mean(m[f'hot_{j}'] for j in range(3,6)),
                         shuffled_30k_ns=m['shuffled_archive'])
            q.update(holdout_ns=m['heldout_uniform'],heldout_uniform_ns=m['heldout_uniform'],heldout_frontier_ns=m['heldout_frontier'])
            vq=[sorted(v['frontier_once_chunk_ns']) for v in z]
            q.update(batch_p95_ns=st.median(v[math.ceil(.95*len(v))-1] for v in vq),p95_chunks=len(vq[0]),
                     p95_unit='p95 of per-query means across one warm sweep of 256-query frontier chunks (last partial chunk included)')
        row['query']=q;rows.append(row)
    return sorted(rows,key=lambda v:(v['dataset'],v['k'],v['variant']))

def experiments(read,opt,binary,event=print):
    global LIVE
    results=[];details={};graphs={}
    LIVE=(results,details,graphs)
    tests=json.loads(subprocess.check_output([str(binary),'selftest']))
    event(dict(event='selftest',result=tests))
    for i in range(4):
        if i==3 and (opt.only or opt.no_synthetic):continue
        if i<3 and opt.only and NAMES[i]!=opt.only:continue
        d=load(read,i) if i<3 else synthetic(opt.synthetic_n)
        n=d['name'];graphs[n]=d['info'];details[n]={}
        for k in opt.k if i<3 else [4]:
            body,detail=corpus(d,k,opt,binary,i);details[n][str(k)]=detail
            event(dict(event='workload',dataset=n,k=k,frontier=detail['heldout_frontier']['instances']))
            if i<3:
                spec=[(x,x,[]) for x in (BASE if k==4 else BASE_SECONDARY)+BSBI]
                if k==4 and n in (NAMES[0],NAMES[2]):
                    spec.append(('bsbi-dict-tile512','bsbi-dict',['--stripe','512']))
                if k==4 and n==NAMES[0]:
                    spec.extend([('bsbi-dense-no-groups','bsbi-dense',['--groups','none','--no-dedup']),
                                 ('bsbi-dense-out-groups','bsbi-dense',['--groups','out','--no-dedup']),
                                 ('bsbi-dense-before-row-equivalence','bsbi-dense',['--no-dedup'])])
            else:
                spec=[('bsbi-sparse16','bsbi-sparse16',[]),('bsbi-sparse16-tile512','bsbi-sparse16',['--stripe','512']),
                      ('bsbi-sparse16-limit2MiB','bsbi-sparse16',['--index-mib','2']),('k-hybrid','k-hybrid',[])]
            for repeat in range(opt.repeats if k==4 and i<3 else 1):
                # Same permuted workloads for all variants within a repeat.
                for j in np.random.default_rng(opt.seed+13*i+k+repeat).permutation(len(spec)):
                    tag,mode,argv=spec[j]
                    args=['--seed',str(opt.seed+17*repeat),'--core',str(opt.core),*argv]
                    if opt.verify_only:args+=['--verify-only']
                    x=json.loads(invoke(binary,mode,body,args))
                    if x['status']=='ok':
                        expected=[detail[w]['instances'] for w in PARTS]
                        if x['checked']!=expected or any(x['errors']) or x['pinned_cpu']<0:
                            raise RuntimeError(f'correctness or affinity failed: {n} k={k} {tag} {x}')
                        if i<3 and k==4 and mode in ['k-hybrid','k-dominance']:
                            b=0 if mode=='k-hybrid' else 1
                            assert x['probes'][0]==ARCHIVED[i][b+2] and x['index_bytes']==ARCHIVED[i][b],x
                    elif not (x['status']=='budget_rejected' and mode.startswith('bsbi-')):
                        raise RuntimeError(f'unexpected failure: {n} k={k} {tag} {x}')
                    if i==3 and tag.endswith('limit2MiB') and x['status']!='budget_rejected':
                        raise RuntimeError('synthetic capacity rejection not exercised')
                    x.update(dataset=n,k=k,variant=tag,repeat=repeat,options=argv)
                    results.append(x)
                    r=x.get('ns_per_query_rounds',{}).get('shuffled_archive',[])
                    event(dict(event='benchmark',dataset=n,k=k,variant=tag,rep=repeat,build=x['build_seconds'],
                               bytes=x.get('index_bytes'),rss=x['peak_rss_bytes'],mix=round(st.median(r),3) if r else None,status=x['status']))
    rows=grouped(results);m={(r['dataset'],r['k'],r['variant']):r for r in rows};comparisons=[]
    for n in NAMES:
        choices=[v for v in BSBI if (n,4,v) in m and m[n,4,v]['status']=='ok']
        if not choices or opt.verify_only:continue
        a=min(choices,key=lambda v:(m[n,4,v]['build']['index_bytes'],v))
        x=m[n,4,a];runs={}
        for b in BASE:
            y=m[n,4,b]
            l=x['query']['shuffled_30k_ns'];r=y['query']['shuffled_30k_ns']
            extra=x['build']['seconds']-y['build']['seconds']
            runs[b]=dict(shuffled_speedup=r/l,frontier_speedup=y['query']['heldout_frontier_ns']/x['query']['heldout_frontier_ns'],
                         candidate_index_ratio=x['build']['index_bytes']/y['build']['index_bytes'],
                         break_even_queries=math.ceil(extra/((r-l)*1e-9)) if extra>0 and r>l else 0 if r>l else None)
        comparisons.append(dict(dataset=n,k=4,candidate=a,versus=runs))
    cpu=re.search(r'^model name\s*:\s*(.+)$',Path('/proc/cpuinfo').read_text(),re.M)
    hw=dict(cpu=cpu[1],arch=platform.machine(),os='Linux',kernel=platform.release(),
            gpp_version=subprocess.check_output(['g++','-dumpfullversion'],text=True).strip(),
            gcc_flags='-O3 -march=native -std=c++17',requested_cpu=opt.core,binary_sha256=sha(binary.read_bytes()),
            rss='Linux /proc/self/status VmHWM in fresh process, before reading queries')
    protocol=dict(archived='published full BFS labels, 6×5000 per graph and k; chronological batch arrangement balanced then uniform',
                  heldout='no (s,t) overlap with any archived k for the same graph; topology-only index is built before reading these queries',
                  compile='all same binary, new standalone C++ implementation; K-Reach uses fixed archived cover and row-streamed construction',
                  query='warm; 11 rounds with randomized workload and process order; medians by process, then by repeat; hot_5k_ns averages the six batch medians',
                  p95='p95 of means across warm 256-query frontier chunks, not per-request or RPC',
                  index_bytes='sum of logical deployment arrays, excluding allocation slack and common input graph used to build',
                  build='starts at in-memory forward/reverse CSR and available cover; excludes loading and tests; peak includes whole child+inputs',
                  tile_cap='bounds the two DP layers only, not extra transpose/index data; conservative index payload cap',
                  choice='main layout per graph is feasible BSBI layout with smallest logical index bytes (tie by name); all variants listed; selection uses no query or latency',
                  seeds=dict(generator_seed=opt.seed,holdout_requested_per_workload=opt.holdout,repeats_k4=opt.repeats))
    return dict(schema_version=1,archived_commit=REF,hardware=hw,protocol=protocol,datasets=graphs,workloads=details,
                results=rows,comparisons=comparisons,selftest=tests,
                totals=dict(archive_query_instances=sum(w['archive']['instances'] for v in details.values() for w in v.values()),
                            archive_unique_graph_k_pairs=sum(w['archive']['unique_pairs'] for v in details.values() for w in v.values()),
                            successful_graph_k_variants=sum(v['status']=='ok' for v in rows),
                            budget_rejections=sum(v['status']=='budget_rejected' for v in rows))),results

def encode_results(summary,raw):
    a=(json.dumps(summary,ensure_ascii=False,indent=2)+'\n').encode()
    b=gzip.compress(''.join(json.dumps(v,ensure_ascii=False,separators=(',',':'))+'\n' for v in raw).encode(),mtime=0)
    return dict([('summary.json',a),('runs.jsonl.gz',b),('checksums.sha256',f'{sha(a)}  summary.json\n{sha(b)}  runs.jsonl.gz\n'.encode())])

def main():
    opt=parsers().parse_args();binary=opt.bin.resolve()
    if opt.repeats<1 or opt.holdout<=0 or opt.holdout%2 or opt.synthetic_n<2049:
        raise ValueError('positive repeats, positive even holdout count, and stress N ≥ 2049 required')
    s,r=experiments(lambda f:(opt.repo/f).read_bytes(),opt,binary,lambda x:print(json.dumps(x),flush=True))
    opt.output.mkdir(parents=True,exist_ok=True)
    for n,b in encode_results(s,r).items():(opt.output/n).write_bytes(b)

if __name__=='__main__':main()
