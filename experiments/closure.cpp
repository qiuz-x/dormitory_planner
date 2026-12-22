#include "closure.h"
int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus c(data);c.readSurveys();
    Bridge solver(c,plan,stoi(argv[4]));
    auto before=solver.totalLoss();
    solver.build(stoi(argv[7])-solver.years.front().year,c.blockId.at(argv[8]));
    solver.run(stoi(argv[5]),argv[6],argc>9?stod(argv[9]):1.25);
    solver.finish(plan,before);
    ofstream(argv[3])<<plan.dump()<<'\n';
}
