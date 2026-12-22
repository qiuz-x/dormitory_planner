// A resident can move out of the trial roster even while her room index
// still points to the old placement. Compare the estimate with a real swap.
#include "../problem_168/corridor.h"
#include <iostream>

int main(int argc,char** argv) {
    Json data,plan;
    ifstream(argv[1])>>data;ifstream(argv[2])>>plan;
    Campus c(data);c.readSurveys();
    Corridor s(c,plan,0);
    s.init();
    int t=1,a=c.roomId.at("C"),b=c.roomId.at("D");
    int i=c.studentId.at("b"),j=c.studentId.at("c");
    s.lo=s.hi=t;
    for(int r:{a,b}) {
        s.roomAt[r]=s.doors.size();
        s.doors.emplace_back();s.doors.back().r=r;
        for(int id:s.years[t].people[r])s.add(t,id);
    }
    s.setup();
    Mask moving=bit(s.local[i])|bit(s.local[j]);
    int estimated=0;
    for(int d:{0,1}) {
        Mask old=s.doors[d].people;
        estimated+=s.roomPrice(d,old^moving)-s.roomPrice(d,old);
    }
    int exact=s.trySteps({{t,i,j,a,b}},false);
    cout<<"former roommate, estimated "<<estimated<<" exact "<<exact<<endl;
    return estimated==exact && exact==14 ? 0 : 1;
}
