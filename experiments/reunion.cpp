#include "reunion.h"

int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus c(data);c.readSurveys();
    Reunion a(c,plan,stoi(argv[4]));
    auto initial=a.totalLoss();
    a.sweep();
    cerr<<"assignments "<<a.tests<<" improved "<<a.joined<<" prior "<<a.repairedBefore<<endl;
    a.finish(plan,initial);
    ofstream out(argv[3]);out<<plan.dump()<<'\n';
}
