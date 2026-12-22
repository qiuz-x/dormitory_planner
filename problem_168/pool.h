#pragma once
// A building change must travel with the department's other changes.
// A connected component contains complete student trajectories and all
// other changes touching the same (year, room), so capacities are preserved.
#include "ranking_search.h"

struct Pool : RankingSearch {
    using RankingSearch::RankingSearch;
    void improve(vector<Step>& moves,bool cross) {
        if(moves.empty())return;
        if(!cross) {
            if(trySteps(moves,false)<0)trySteps(moves);
            return;
        }
        int initial=change;
        long long old=totalLoss();
        if(trySteps(moves,true,true)<1000000) {
            long long delta=totalLoss()-old;
            if(delta<0)change=initial+delta;
            else {
                reverse(moves.begin(),moves.end());
                for(auto& step:moves)swap(step.a,step.b);
                trySteps(moves,true,true);
                if(change!=initial)throw runtime_error("rollback");
            }
        }
    }
    int merge(const vector<vector<int>>& candidate) {
        int n=c.students.size();
        vector<int> parent(n);
        for(int i=0;i<n;++i)parent[i]=i;
        auto root=[&](int i) {
            while(i!=parent[i]) {
                parent[i]=parent[parent[i]];
                i=parent[i];
            }
            return i;
        };
        vector<Step> moves;
        for(int t=0;t<(int)years.size();++t) {
            vector<int> owner(c.rooms.size(),-1);
            for(int i=0;i<n;++i) {
                int from=years[t].room[i],to=candidate[t][i];
                if(from==to)continue;
                moves.push_back({t,i,-1,from,to});
                for(int r:{from,to}) {
                    if(owner[r]<0)owner[r]=i;
                    else parent[root(i)]=root(owner[r]);
                }
            }
        }
        map<int,vector<Step>> groups;
        for(auto step:moves)groups[root(step.i)].push_back(step);
        int saved=change;
        // Join all trajectories using the same building transition. This
        // preserves department assignments and vacancy counts by building.
        map<int,int> participant;
        for(auto& g:groups)for(auto step:g.second) {
            int a=c.rooms[step.a].block,b=c.rooms[step.b].block;
            if(a==b)continue;
            for(int k:{a,b}) {
                if(participant.count(k))parent[root(step.i)]=root(participant[k]);
                participant[k]=step.i;
            }
        }
        map<int,vector<Step>> migrations;
        for(auto& g:groups) {
            bool allowed=true;
            for(auto s:g.second)if(c.rooms[s.a].block!=c.rooms[s.b].block)allowed=false;
            if(!allowed) {
                auto& cluster=migrations[root(g.first)];
                cluster.insert(cluster.end(),g.second.begin(),g.second.end());
            }
            else if(trySteps(g.second,false)<0)trySteps(g.second);
        }
        for(auto& entry:migrations)improve(entry.second,true);
        // A floor may close only after several independent room changes.
        // Compare the remaining differences for each whole building as well.
        if(migrations.empty()) {
            map<int,vector<Step>> blocks;
            for(auto s:moves) {
                s.a=years[s.t].room[s.i];
                if(s.a!=s.b)blocks[c.rooms[s.a].block].push_back(s);
            }
            for(auto& entry:blocks)
                if(trySteps(entry.second,false)<0)trySteps(entry.second);
        }
        // A move across time can couple two buildings even if no individual
        // placement changes building. Compare the entire donor as a fallback.
        vector<Step> rest;
        bool cross=false;
        for(auto s:moves) {
            s.a=years[s.t].room[s.i];
            if(s.a==s.b)continue;
            rest.push_back(s);
            if(c.rooms[s.a].block!=c.rooms[s.b].block)cross=true;
        }
        improve(rest,cross);
        return saved-change;
    }
};
