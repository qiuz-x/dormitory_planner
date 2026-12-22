#pragma once
#include "../problem_168/ranking_search.h"

// Move a pair of former roommates to any common room. Return up to
// two displaced stays to the released rooms or other free beds.
struct Reunion : RankingSearch {
    using RankingSearch::RankingSearch;
    struct Stay {int i,lo,hi,r;bool fixed;};
    long long tests=0;
    int joined=0,best,targetCost,at;
    int repairedBefore=0;
    vector<vector<int>> open;
    void refresh() {
        open.clear();
        open.resize(c.blocks.size());
        for(int b=0;b<int(blockRooms.size());++b)for(int r:blockRooms[b])
            if(int(years[at].people[r].size())<years[at].beds[r])open[b].push_back(r);
    }
    vector<Step> chosen;

    Stay interval(int t,int i) const {
        int a=t,b=t,r=years[t].room[i];
        while(a && years[a-1].room[i]==r)--a;
        while(b+1<int(years.size()) && years[b+1].room[i]==r)++b;
        bool fixed=!a && previous[i]==r;
        for(int k=a;k<=b;++k)if(years[k].locked[i])fixed=true;
        return {i,a,b,r,fixed};
    }
    bool allowed(Stay s,int r) const {
        if(r==s.r)return true;
        if(s.fixed || (c.students[s.i].access && !c.rooms[r].access))return false;
        for(int k=s.lo;k<=s.hi;++k) {
            auto& y=years[k];
            if(!y.beds[r] || !y.floorCount[y.dept[s.i]][floor[r]])return false;
        }
        return true;
    }
    void add(vector<Step>& path,Stay s,int r) {
        if(s.r!=r)for(int k=s.lo;k<=s.hi;++k)path.push_back({k,s.i,-1,s.r,r});
    }
    // Count beds at the end of the transaction, including years in which
    // displaced stays have different arrival and departure dates.
    bool fits(const vector<Step>& path) const {
        for(auto s:path) {
            const auto& y=years[s.t];
            int n=y.people[s.b].size();
            for(auto e:path)if(e.t==s.t)n+=(e.b==s.b)-(e.a==s.b);
            if(n>y.beds[s.b])return false;
        }
        return true;
    }
    void settle(const vector<Stay>& out,int k,int a,int b,vector<Step>& path) {
        if(best<=-targetCost)return;
        if(k==int(out.size())) {
            if(!fits(path))return;
            ++tests;
            int fee=trySteps(path,false);
            if(fee<best) {best=fee;chosen=path;}
            return;
        }
        auto s=out[k];
        int n=path.size();
        const auto& pool=open[c.rooms[a].block];
        for(int h=-2;h<int(pool.size()) && best>-targetCost;++h) {
            int r=h==-2?a:h==-1?b:pool[h];
            if(h>=0 && (r==a || r==b))continue;
            if(r==s.r || !allowed(s,r))continue;
            if(r!=a && r!=b) {
                bool free=true;
                for(int z=s.lo;z<=s.hi;++z) {
                    const auto& y=years[z];
                    if(int(y.people[r].size())>=y.beds[r])free=false;
                }
                if(!free)continue;
            }
            add(path,s,r);
            settle(out,k+1,a,b,path);
            path.resize(n);
        }
    }
    void pairUp(int t,int i,int j) {
        at=t;
        Stay a=interval(t,i),b=interval(t,j);
        if(a.r==b.r || c.rooms[a.r].block!=c.rooms[b.r].block)return;
        if(a.fixed && b.fixed)return;
        refresh();
        for(int r:blockRooms[c.rooms[a.r].block]) {
            if(best<=-targetCost)return;
            if(!allowed(a,r) || !allowed(b,r))continue;
            vector<Step> path;
            add(path,a,r);add(path,b,r);
            vector<Stay> list;
            for(int p:years[t].people[r])if(p!=i && p!=j) {
                auto s=interval(t,p);
                if(!s.fixed)list.push_back(s);
            }
            int required=int(years[t].people[r].size())+(a.r!=r)+(b.r!=r)-years[t].beds[r];
            if(required<=0)settle({},0,a.r,b.r,path);
            for(int u=0;u<int(list.size());++u) {
                if(required<=1)settle({list[u]},0,a.r,b.r,path);
                for(int v=0;v<u;++v)settle({list[u],list[v]},0,a.r,b.r,path);
            }
        }
    }
    void sweep(int block=-1) {
        for(int t=0;t<int(years.size());++t) {
            auto& y=years[t];
            for(int i=0;i<int(y.room.size());++i) {
                int r=y.room[i];
                if(r<0 || !c.survey[i].keep || !y.wish[i])continue;
                if(block>=0 && c.rooms[r].block!=block)continue;
                int prev=t?years[t-1].room[i]:previous[i];
                if(prev<0 || y.beds[prev])continue;
                auto mates=t?years[t-1].people[prev]:previousPeople[prev];
                bool together=false;
                for(int j:mates)if(i!=j && y.room[j]==r)together=true;
                if(together)continue;
                best=0;chosen.clear();
                targetCost=c.survey[i].keepCost;
                for(int j:mates)if(i!=j && y.room[j]>=0)pairUp(t,i,j);
                if(t>0 && best>-targetCost) {
                    // After a closure, a pair can be reunited by revisiting
                    // the last shared year as well as the destination.
                    auto now=y.people[r];
                    int after=best;
                    for(int j:now)if(j!=i && years[t-1].room[j]>=0)
                        pairUp(t-1,i,j);
                    repairedBefore+=best<after;
                }
                if(best<0) {trySteps(chosen);++joined;}
            }
        }
    }
};
