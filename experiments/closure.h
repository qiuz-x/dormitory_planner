#pragma once
#include "../problem_168/corridor.h"
// Between two consecutive closures, keep each student's stay intact.
// Combine changes at the first closure, the intermediate intake and the return.
struct Bridge : Corridor {
    using Corridor::Corridor;
    struct Span {int i,t,z;};
    vector<Span> spans;
    vector<vector<int>> at;
    vector<int> hot,wing,activeIds;
    vector<vector<int>> choices;
    int start,end;
    // A focused pass can gather an intake in one of its existing floors.
    // The extra pressure guides proposals only. The saved price is exact.
    vector<int> partner,focusIds;
    vector<char> scope,require;
    int chosenFloor=-1;
    double pressure=0;
    // An optional change of department floors. Only the selected floors
    // participate. They can include a new destination for a department.
    vector<vector<char>> allowed;
    vector<int> mixed,need,urgent;
    int pending=0;
    double weight=0;
    bool sameDeparture(Span s,int r) const {
        if(s.z+1>=int(years.size()))return true;
        const auto& next=years[s.z+1];
        int q=next.room[s.i];
        if(q<0 || !next.beds[r])return true;
        return !allowed.empty() && next.transfer[s.i] && c.rooms[q].block!=c.rooms[r].block;
    }
    double bias(int j,int r) const {
        return mixed[floor[r]]>1 ? 0 : weight*need[j];
    }
    int outside(int j,int r) const {
        if(!allowed.empty()) {
            auto s=spans[j];
            return !allowed[years[s.t].dept[s.i]][floor[r]];
        }
        return !require.empty() && require[j] && floor[r]!=chosenFloor;
    }
    void build(int t,int b) {
        init();start=t;
        auto& y=years[t];int n=y.room.size();
        if(partner.empty())partner.assign(n,-1);
        end=t+1;
        while(end<int(years.size())) {
            bool open=false;
            for(int r:blockRooms[b])if(years[end].beds[r])open=true;
            if(!open)break;
            ++end;
        }
        at.assign(years.size(),vector<int>(n,-1));
        map<int,int> other;
        wing.assign(c.rooms.size(),-1);
        for(int r=0;r<int(c.rooms.size());++r) {
            int u=suite[r];
            if(other.count(u))wing[r]=other[u],wing[other[u]]=r;
            other[u]=r;
        }
        // Only intake and moves forced by a closure are eligible.
        // Ending a stay at an open room would change the moving penalty.
        for(int k=t;k<=min(end,int(years.size())-1);++k) {
            auto& v=years[k];
            for(int i=0;i<n;++i) {
                int r=v.room[i],p=k ? years[k-1].room[i] : previous[i];
                if(r<0 || v.locked[i])continue;
                if(!allowed.empty() && (k==end || c.rooms[r].block!=b || !mixed[floor[r]]))continue;
                if(k==end) {
                    if(p<0 || v.beds[p] || c.rooms[p].block!=b)continue;
                } else if(c.rooms[r].block!=b || (p>=0 && v.beds[p]))continue;
                int z=k;
                bool ok=true;
                while(z+1<int(years.size()) && years[z+1].room[i]==r) {
                    ++z;
                    if(years[z].locked[i])ok=false;
                }
                if(!sameDeparture({i,k,z},r))ok=false;
                if(!ok)continue;
                int index=spans.size();
                spans.push_back({i,k,z});
                for(int h=k;h<=z;++h)at[h][i]=index;
            }
        }
        choices.resize(spans.size());
        for(int j=0;j<int(spans.size());++j) {
            Span s=spans[j];
            int a=years[s.t].room[s.i];
            for(int r:blockRooms[c.rooms[a].block])if(legal(s,r))choices[j].push_back(r);
            if(choices[j].size()>1)activeIds.push_back(j);
        }
    }
    bool legal(Span s,int r) {
        if(!scope.empty()) {
            if(r<0 || !scope[floor[r]])return false;
            auto& y=years[s.t];
            if(y.offered[s.i]==y.room[s.i] && r!=y.room[s.i])return false;
        }
        if(r<0 || (c.students[s.i].access && !c.rooms[r].access))return false;
        if(c.rooms[r].block!=c.rooms[years[s.t].room[s.i]].block)return false;
        if(!sameDeparture(s,r))return false;
        for(int k=s.t;k<=s.z;++k) {
            auto& y=years[k];
            if(!y.beds[r])return false;
            int d=y.dept[s.i],a=y.room[s.i];
            if(allowed.empty()) {
                if(!y.floorCount[d][floor[r]])return false;
            } else {
                if(!allowed[d][floor[r]] || (y.offered[s.i]==a && r!=a))return false;
                if(s.t>start+1 && floor[a]!=floor[r])return false;
            }
        }
        return true;
    }
    void refresh() {
        hot.clear();urgent.clear();
        for(int j:activeIds) {
            Span s=spans[j];
            if(!allowed.empty() && outside(j,years[s.t].room[s.i]))urgent.push_back(j);
            for(int h=s.t;h<=s.z;++h) {
                auto& y=years[h];
                int i=s.i;
                bool bad=y.wish[i] || personEdges(y,i,-1);
                if(h+1<int(years.size()) && c.survey[i].keep && years[h+1].wish[i])bad=true;
                if(!bad)continue;
                hot.push_back(j);break;
            }
        }
    }
    int destination(int j) {
        Span s=spans[j];
        auto& y=years[s.t];
        int i=s.i,a=y.room[i];
        if((y.prevId[i]>=0 || y.nextId[i]>=0) && pick(5)) {
            int v=pick(2);
            int k=v?y.prevId[i]:y.nextId[i];
            int r=k<0?a:y.room[k];
            if(pick(4)==0)return r;
            if(pick(6)==0)return pick(2)?left[a]:right[a];
            return v?right[r]:left[r];
        }
        if(!peers[i].empty() && pick(2)) {
            int r=y.room[peers[i][pick(peers[i].size())]];
            if(r>=0)return pick(2) && wing[r]>=0?wing[r]:r;
        }
        if(!allowed.empty() && s.z+1<int(years.size()) && pick(3)==0) {
            auto& next=years[s.z+1];
            int q=next.room[i];
            if(q>=0 && !next.beds[a]) {
                auto& row=next.people[q];
                int j=row[pick(row.size())];
                if(i!=j && y.room[j]>=0 && (c.survey[i].keep || c.survey[j].keep))return y.room[j];
            }
        }
        if(c.survey[i].keep && pick(2)) {
            int p=s.t ? years[s.t-1].room[i] : previous[i];
            if(p>=0) {
                auto& v=s.t ? years[s.t-1].people[p] : previousPeople[p];
                int k=v[pick(v.size())];
                if(k!=i && y.room[k]>=0)return y.room[k];
            }
        }
        return choices[j][pick(choices[j].size())];
    }
    void apply(Span s,int r) {
        for(int k=s.t;k<=s.z;++k)edit(k,s.i,-1,r);
    }
    int sidekick(Span s,int r) {
        int a=years[s.t].room[s.i];
        // -1 means the resident may move alone, -2 rules out the move.
        if(partner[s.i]>=0) {
            int j=at[s.t][partner[s.i]];
            return j>=0 && legal(spans[j],r)?j:-2;
        }
        if(!pick(5))return -1;
        for(int i:years[s.t].people[a]) {
            int j=at[s.t][i];
            if(i==s.i || j<0 || partner[i]>=0)continue;
            auto& v=spans[j];
            auto& prev=s.t ? years[s.t-1].room : previous;
            bool prior=prev[i]>=0 && prev[i]==prev[s.i];
            bool later=s.z+1<int(years.size()) && years[s.z+1].room[i]>=0 && years[s.z+1].room[i]==years[s.z+1].room[s.i];
            if((prior || later) && (c.survey[i].keep || c.survey[s.i].keep) && legal(v,r))return j;
        }
        return -1;
    }
    int balance(int k,const vector<int>& go,const vector<int>& back) const {
        int diff=0;
        for(int j:go)if(spans[j].t<=k && k<=spans[j].z)++diff;
        for(int j:back)if(spans[j].t<=k && k<=spans[j].z)--diff;
        return diff;
    }
    bool attempt(double temp) {
        auto& pool=hot.empty() || pick(3)?activeIds:hot;
        int i=pool[pick(pool.size())];
        if(!urgent.empty() && !pick(3))i=urgent[pick(urgent.size())];
        if(!focusIds.empty() && !pick(5))i=focusIds[pick(focusIds.size())];
        Span s=spans[i];
        int a=years[s.t].room[s.i],b=destination(i);
        if(outside(i,a) && (!allowed.empty() || pick(2))) {
            int k=partner[s.i]>=0 && c.students[partner[s.i]].access?at[s.t][partner[s.i]]:i;
            b=choices[k][pick(choices[k].size())];
        }
        if(b<0 || b==a || !legal(s,b))return false;

        // Each year may have a different resident available for the return swap.
        vector<int> go{i},back;
        int mate=sidekick(s,b);
        if(mate==-2)return false;
        if(mate>=0)go.push_back(mate);
        for(int k=start;k<int(years.size());++k) {
            auto& y=years[k];
            int diff=balance(k,go,back);
            if(diff>0) {
                auto& row=y.people[b];
                int need=int(row.size())+diff-y.beds[b];
                if(need<=0 && k==s.t && !pick(3) && !row.empty())need=1;
                if(need>0 && row.empty())return false;
                if(need>0) {
                    int h=pick(row.size());
                    for(int l=0;l<int(row.size()) && need>0;++l) {
                        int j=at[k][row[(h+l)%row.size()]];
                        if(j<0 || find(back.begin(),back.end(),j)!=back.end() || !legal(spans[j],a))continue;
                        int m=sidekick(spans[j],a);
                        if(m==-2)continue;
                        back.push_back(j);--need;
                        if(m>=0 && find(back.begin(),back.end(),m)==back.end())back.push_back(m),--need;
                    }
                    if(need>0)return false;
                }
            }
        }
        for(int k=start;k<int(years.size());++k) {
            auto& y=years[k];
            int diff=balance(k,go,back);
            if(int(y.people[b].size())+diff>y.beds[b] || int(y.people[a].size())-diff>y.beds[a])return false;
        }
        // A swap may temporarily overfill a room. Only the final rosters count.
        int old=change,extra=0;
        for(int j:go)extra+=outside(j,b)-outside(j,a);
        for(int j:back)extra+=outside(j,a)-outside(j,b);
        double hint=0;
        if(!allowed.empty()) {
            for(int j:go)hint+=bias(j,b)-bias(j,a);
            for(int j:back)hint+=bias(j,a)-bias(j,b);
        }
        for(int j:go)apply(spans[j],b);
        for(int j:back)apply(spans[j],a);
        double delta=change-old+hint+extra*pressure;
        if(delta>0 && rng()>rng.max()*exp(-delta/temp)) {
            for(int j:back)apply(spans[j],b);
            for(int j:go)apply(spans[j],a);
            return false;
        }
        if(!allowed.empty())pending+=extra;
        return true;
    }
    void run(int budget,string stop,double heat) {
        int low=0,moves=0;
        vector<int> best;
        auto save=[&](){
            best.clear();
            for(auto s:spans)best.push_back(years[s.t].room[s.i]);
            low=change;
        };
        save();
        for(int n=0;n<budget && !activeIds.empty();++n) {
            if(n%20000==0) {
                if(ifstream(stop))break;
                refresh();
            }
            double progress=double(n)/budget;
            if(!focusIds.empty())pressure=min(50.,.5+130*progress);
            if(!attempt(heat*exp(-(focusIds.empty()?1.9:2.)*progress)))continue;
            ++moves;
            if(change<low)save();
        }
        for(int i=0;i<int(spans.size());++i)if(years[spans[i].t].room[spans[i].i]!=best[i])apply(spans[i],best[i]);
        cerr<<"spans "<<spans.size()<<" accepted "<<moves<<" change "<<change<<endl;
    }
};
