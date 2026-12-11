#include "../room_pairs/campus.h"
#include <tuple>
#include "ranking_search.h"


int main(int argc,char** argv) {
    if(argc!=6){cerr<<"planner input.json start.json output.json passes seed\n";return 1;}
    Json data,plan;ifstream input(argv[1]),start(argv[2]);input>>data;start>>plan;
    Campus c(data);c.readSurveys();PacketSearch s(c,plan,stoi(argv[5]));long long old=s.totalLoss();
    s.run(plan,stoi(argv[4]));RankingSearch check(c,plan,0);
    if(check.totalLoss()!=old+s.change)throw runtime_error("Packet score mismatch");
    ofstream out(argv[3]);out<<plan.dump();cerr<<"loss="<<old+s.change<<"\n";return out?0:1;
}
