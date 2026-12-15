#pragma once
#include "corridor.h"

struct Optimizer : Corridor {
    using Corridor::Corridor;
    int width,steps,strength,depth;
    bool pairs=false;

    void undo(int checkpoint) {
        vector<Step> reverse;
        while((int)logbook.size()>checkpoint) {
            auto s=logbook.back();logbook.pop_back();swap(s.a,s.b);reverse.push_back(s);
        }
        trySteps(reverse,true,true);
    }
    vector<Target> frontier(int from) {
        set<pair<int,int>> rooms;
        for(int k=from;k<int(logbook.size());++k) {
            auto s=logbook[k];
            rooms.insert({s.t,s.a});rooms.insert({s.t,s.b});
        }
        vector<Target> tasks;
        for(auto p:rooms) {
            int t=p.first,r=p.second;
            auto& y=years[t];
            for(int i:y.people[r]) {
                int a=y.prevId[i],b=y.nextId[i];
                if(a>=0 && edge(y.room[a],r))tasks.push_back({t,a,-1});
                if(b>=0 && edge(r,y.room[b]))tasks.push_back({t,i,-1});
                if(y.offered[i]>=0 && y.offered[i]!=r)tasks.push_back({t,i,y.offered[i]});
                if(y.wish[i])tasks.push_back({t,i,r});
                for(int h:peers[i])if(y.room[h]>=0 && dist(r,y.room[h]))tasks.push_back({t,i,y.room[h]});
            }
        }
        shuffle(tasks.begin(),tasks.end(),rng);
        return tasks;
    }
    struct Goal {int t,i,j;};
    // Weight a single broken link, then repair damage in the touched rooms.
    void fix(Goal g) {
        if(!pairs) {fixOrder(g);return;}
        auto& y=years[g.t];
        int a=y.room[g.i],b=g.j<0?y.offered[g.i]:y.room[g.j];
        if(a==b || c.rooms[a].block!=c.rooms[b].block)return;
        int dist0=g.j<0?1:dist(a,b);
        if(!dist0)return;
        int initial=change;
        logbook.clear();
        friendA=g.i;friendB=g.j;extra=strength;
        region({g.t,g.i,b},width,steps,5);
        friendA=friendB=-1;extra=0;
        if(change<=initial)return;
        int after=g.j<0?int(y.room[g.i]!=b):dist(y.room[g.i],y.room[g.j]);
        if(after>=dist0) {undo(0);return;}
        settle(initial);
    }
    void fixOrder(Goal g) {
        auto& y=years[g.t];
        if(!edge(y.room[g.i],y.room[g.j]))return;
        logbook.clear();
        int initial=change;
        focus=g.i;extra=strength;
        region({g.t,g.i,-1},width,steps,5);
        focus=-1;extra=0;
        if(change<=initial)return;
        if(edge(y.room[g.i],y.room[g.j])) {undo(0);return;}
        settle(initial);
    }
    void settle(int initial) {
        int end=change,len=logbook.size();
        vector<Target> options=frontier(0);
        for(int k=0;k<depth && !options.empty() && change>initial;++k) {
            auto q=options.back();options.pop_back();
            int checkpoint=logbook.size(),was=change;
            if(q.room<0 && k<depth/2 && !pick(3)) {
                focus=q.person;extra=1;
            }
            region(q,8+pick(6),max(250,steps/2),4);
            focus=-1;extra=0;
            if(change>end+orderW)undo(checkpoint);
            if(change<end){end=change;len=logbook.size();}
            if((change!=was || options.empty()) && int(logbook.size())>checkpoint) {
                auto next=frontier(checkpoint);
                options.insert(options.end(),next.begin(),next.end());
            }
        }
        undo(end>initial ? 0 : len);
    }

    // Retain neutral transitions while exploring. Undo them afterwards
    // wherever they no longer support an improvement.
    vector<vector<Step>> history;
    void remember() {
        map<pair<int,int>,int> startRoom;
        for(auto s:logbook)startRoom.emplace(make_pair(s.t,s.i),s.a);
        vector<Step> back;
        for(auto item:startRoom) {
            int t=item.first.first,i=item.first.second,r=item.second,q=years[t].room[i];
            if(r!=q)back.push_back({t,i,-1,q,r});
        }
        if(!back.empty())history.push_back(back);
    }
    bool canReverse(const vector<Step>& back) {
        map<pair<int,int>,int> diff;
        for(auto s:back) {
            if(years[s.t].room[s.i]!=s.a)return false;
            --diff[{s.t,s.a}];++diff[{s.t,s.b}];
        }
        for(auto x:diff)if(x.second>0) {
            int t=x.first.first,r=x.first.second;
            if(int(years[t].people[r].size())+x.second>years[t].beds[r])return false;
        }
        return true;
    }
    void prune() {
        int n=history.size();
        for(int pass=0;pass<3;++pass)for(int j=n-1;j>=0;--j) {
            auto& back=history[j];
            if(!back.empty() && canReverse(back) && trySteps(back)<=0) {
                back.clear();
            }
        }
    }

    void optimize(int rounds) {
        init();
        guided=lookAhead=cycles=true;
        width=11; steps=1200; strength=3; depth=12;
        // Alternate between intake order and peer or offer penalties.
        for(int pass=0;pass<2*rounds;++pass) {
            pairs=pass%2;
            cutoff=pairs ? 23 : 22;
            vector<Goal> tasks;
            for(int t=0;t<int(years.size());++t) {
                auto& y=years[t];
                for(int i=0;i<int(y.room.size());++i) {
                    int r=y.room[i];if(r<0)continue;
                    if(!pairs) {
                        int j=y.nextId[i];
                        if(j>=0 && edge(r,y.room[j]))tasks.push_back({t,i,j});
                        continue;
                    }
                    if(y.offered[i]>=0 && y.offered[i]!=r && y.floorCount[y.dept[i]][floor[y.offered[i]]])
                        tasks.push_back({t,i,-1});
                    for(int j:peers[i])if(j>i && y.room[j]>=0 && dist(r,y.room[j])) {
                        if(t && years[t-1].room[i]==r && years[t-1].room[j]==y.room[j])continue;
                        if(pick(2))tasks.push_back({t,i,j});else tasks.push_back({t,j,i});
                    }
                }
            }
            shuffle(tasks.begin(),tasks.end(),rng);
            for(auto job:tasks) {
                logbook.clear();
                int old=change;fix(job);
                if(change==old && !logbook.empty())remember();
            }
        }
        prune();
    }
};
