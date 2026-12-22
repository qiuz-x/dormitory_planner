#include <algorithm>
#include <iostream>
#include <numeric>
#include <random>
#include <vector>
using namespace std;
#include "../experiments/assignment.h"
using matching::assignment;
using matching::INF;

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
