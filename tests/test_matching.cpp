#include <algorithm>
#include <iostream>
#include <numeric>
#include <random>
#include <vector>
using namespace std;
const int INF = 10000000;
vector<int> assignment(const vector<vector<int>>& cost) {
    int n=cost.size();
    vector<int> u(n+1),v(n+1),owner(n+1),parent(n+1);
    for(int row=1;row<=n;++row) {
        owner[0]=row;
        vector<int> dist(n+1,INF);
        vector<bool> seen(n+1);
        int a=0;
        do {
            seen[a]=true;
            int i=owner[a],next=0,delta=INF;
            for(int b=1;b<=n;++b) if(!seen[b]) {
                int price=cost[i-1][b-1];
                if(price<INF && price-u[i]-v[b]<dist[b]) {
                    dist[b]=price-u[i]-v[b];parent[b]=a;
                }
                if(dist[b]<delta) {delta=dist[b];next=b;}
            }
            if(delta==INF)return {};
            for(int b=0;b<=n;++b) {
                if(seen[b]) {u[owner[b]]+=delta;v[b]-=delta;}
                else if(dist[b]<INF)dist[b]-=delta;
            }
            a=next;
        } while(owner[a]);
        while(a) {
            int b=parent[a];
            owner[a]=owner[b];a=b;
        }
    }
    vector<int> result(n);
    for(int b=1;b<=n;++b)result[owner[b]-1]=b-1;
    return result;
}


int main() {
    mt19937 rng(42);
    int tested=0,impossible=0;
    for(int n=1;n<=7;++n)for(int trial=0;trial<200;++trial) {
        vector<vector<int>> c(n,vector<int>(n));
        for(auto& row:c)for(int& v:row)v=(rng()%3==0?INF:int(rng()%241)-120);
        vector<int> p(n);iota(p.begin(),p.end(),0);
        auto price=[&](const vector<int>& order) {
            if(order.empty())return INF;
            int cost=0;
            vector<bool> used(n);
            for(int i=0;i<n;++i) {
                int j=order[i];
                if(used[j] || c[i][j]==INF)return INF;
                used[j]=true;cost+=c[i][j];
            }
            return cost;
        };
        int opt=INF;
        do {opt=min(opt,price(p));}while(next_permutation(p.begin(),p.end()));
        auto sol=assignment(c);
        if(price(sol)!=opt || (sol.empty()!=(opt==INF)))return 1;
        ++tested;
        if(opt==INF)++impossible;
    }
    cout<<tested<<" cases passed, including "<<impossible<<" infeasible"<<endl;
}
