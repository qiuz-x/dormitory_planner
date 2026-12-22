#pragma once
#include <vector>

// Minimum-cost assignment. An edge of cost INF is forbidden.
namespace matching {
const int INF = 10000000;
inline std::vector<int> assignment(const std::vector<std::vector<int>>& cost) {
    using std::vector;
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
}
