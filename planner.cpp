// Build from the course directory with g++ -std=c++11 -O2 planner.cpp -o planner.exe
// Improve a saved plan: planner.exe input.json candidate.json seed starting-plan.json
#include "course-tools/tools/vendor/json.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
using namespace std;
using Json = nlohmann::json;

struct Student {
    string id, department, gender;
    int first, end;
    bool access;
};
struct Room {
    string id;
    int block, beds, floor, position;
    bool access;
};
struct Block { string id, gender; };
struct Group {
    vector<int> members;
    int priority, fixed;
    bool access;
};
struct Cohort {
    vector<int> members, votes;
    string gender;
    int pin = -1;
    double order = 0;
};
struct Survey {
    int hour=-1, tolerance=-1;
    bool quiet=false, dark=false, light=false, sound=false, noise=false;
    bool privateStudy=false, hosts=false, keep=false;
    int keepCost=0, companyType=0;
    string company;
    int bedtimeCost=0, quietCost=0, darkCost=0, studyCost=0, companyCost=0;
};
struct Campus {
    vector<Survey> survey;
    Json input;
    vector<Student> students;
    vector<Room> rooms;
    vector<Block> blocks;
    map<string,int> studentId, roomId, blockId;

    explicit Campus(const Json& data) : input(data) {
        set<string> accessible, needs;
        for (string r : data.value("step_free_rooms", Json::array())) accessible.insert(r);
        for (string i : data.value("needs_step_free", Json::array())) needs.insert(i);
        map<string,int> floors, positions;
        auto& buildings = data.at("buildings");
        for (auto it = buildings.begin(); it != buildings.end(); ++it) {
            blockId[it.key()] = blocks.size();
            blocks.push_back({it.key(), it.value().at("gender")});
            for (auto& floor : it.value().value("floors", Json::object())) {
                int number = floors.size()+1;
                int position=0;
                for (auto& suite : floor)
                    for (string r : suite) {
                        floors[r]=number;
                        positions[r]=position++;
                    }
            }
        }
        auto& locations = data.at("rooms");
        for (auto it = locations.begin(); it != locations.end(); ++it) {
            string r = it.key(), b = it.value();
            roomId[r] = rooms.size();
            rooms.push_back({r,blockId.at(b),data.at("room_capacity").value(r,4),
                             floors[r],positions[r],accessible.count(r)>0});
        }
        auto& roster = data.at("students");
        for (auto it = roster.begin(); it != roster.end(); ++it) {
            auto& p = it.value();
            studentId[it.key()] = students.size();
            students.push_back({it.key(),p.at("department"),p.at("gender"),
                                p.at("first_year"),p.at("end_year"),needs.count(it.key())>0});
        }
    }
    void readSurveys() {
        survey.resize(students.size());
        if(!input.contains("resident_survey")) return;
        const Json& answers=input.at("resident_survey");
        const Json& w=input.at("weights");
        for(auto it=answers.begin();it!=answers.end();++it) {
            Survey& s=survey[studentId.at(it.key())];
            const Json& a=it.value();
            s.hour=a.value("sleep_hour",-1);
            s.tolerance=a.value("bedtime_tolerance",-1);
            s.quiet=a.value("quiet",false);
            s.dark=a.value("dark",false);
            s.noise=a.value("night_noise",false);
            s.privateStudy=a.value("private_study",false);
            s.hosts=a.value("hosts_study",false);
            s.company=a.value("academic_company",string());
            string late=a.value("late_activity",string());
            s.sound=late=="sound" || late=="both";
            s.light=late=="light" || late=="both";
            string priority=a.value("priority",string());
            auto cost=[&](string wish,string term) {
                int factor=wish==priority ? input.at("survey_priority_multiplier").get<int>() : 1;
                return factor*w.at(term).get<int>();
            };
            s.bedtimeCost=cost("bedtime_tolerance","bedtime_mismatch");
            s.quietCost=cost("quiet","quiet_conflict");
            s.darkCost=cost("dark","dark_conflict");
            s.studyCost=cost("private_study","study_conflict");
            s.keep=a.value("keep_roommate",false);
            if(s.keep) s.keepCost=cost("keep_roommate","lost_roommate");
            if(s.company=="same_department") s.companyType=1;
            if(s.company=="different_department") s.companyType=2;
            s.companyCost=cost("academic_company","academic_mismatch");
        }
    }
    vector<int> readRooms(const Json& mapping) const {
        vector<int> result(students.size(),-1);
        for (auto it=mapping.begin(); it!=mapping.end(); ++it)
            result[studentId.at(it.key())]=roomId.at(it.value().get<string>());
        return result;
    }
};

string leader(const map<string,string>& parent, string k) {
    while(parent.count(k)) k=parent.at(k);
    return k;
}

struct Planner {
    const Campus& c;
    mt19937 rng;
    int attempt;
    vector<string> dept;
    vector<int> previous, moves;
    Planner(const Campus& campus,int seed) : c(campus), rng(seed), attempt(seed) {
        for (const Student& p : c.students) dept.push_back(p.department);
        previous=c.readRooms(c.input.at("previous"));
        moves.resize(previous.size());
    }

    // Assign whole department/gender cohorts. Roommate commitments can join cohorts.
    vector<int> chooseBlocks(const Json& y,const vector<int>& active,const vector<Group>& groups,
                             const vector<int>& fixed,const vector<int>& offered,vector<int> space) {
        vector<string> key(c.students.size());
        for(int i : active) key[i]=dept[i]+"/"+c.students[i].gender;
        map<string,string> parent;
        for(const Group& g : groups) {
            string a=leader(parent,key[g.members[0]]);
            for(int i : g.members) {
                string b=leader(parent,key[i]);
                if(a!=b) parent[b]=a;
            }
        }
        map<string,Cohort> table;
        for(int i : active) {
            Cohort& h=table[leader(parent,key[i])];
            h.members.push_back(i);
            h.gender=c.students[i].gender;
            h.votes.resize(c.blocks.size());
            int r=offered[i]>=0 ? offered[i] : previous[i];
            if(r>=0) h.votes[c.rooms[r].block]+=1+4*moves[i];
            int pin=-1;
            const Json& pins=y.at("pinned_blocks");
            if(pins.contains(dept[i]) && pins.at(dept[i]).contains(h.gender))
                pin=c.blockId.at(pins.at(dept[i]).at(h.gender).get<string>());
            if(fixed[i]>=0) pin=c.rooms[fixed[i]].block;
            if(pin>=0) h.pin=pin;
        }
        vector<Cohort> list;
        for(auto& item : table) {
            Cohort& h=item.second;
            h.order=h.members.size();
            if(attempt) h.order*=1.0+(rng()%10000)/10000.0;
            list.push_back(h);
        }
        stable_sort(list.begin(),list.end(),[](const Cohort& a,const Cohort& b){
            if((a.pin>=0)!=(b.pin>=0)) return a.pin>=0;
            return a.order>b.order;
        });
        vector<int> target(c.students.size(),-1);
        for(const Cohort& h : list) {
            int best=-1;
            for(int b=0;b<(int)c.blocks.size();++b) {
                if(c.blocks[b].gender!=h.gender || space[b]<(int)h.members.size()) continue;
                if(h.pin>=0 && h.pin!=b) continue;
                if(best<0 || h.votes[b]>h.votes[best] ||
                   (h.votes[b]==h.votes[best] && space[b]>space[best])) best=b;
            }
            if(best<0) throw runtime_error("no block has space");
            space[best]-=h.members.size();
            for(int i : h.members) target[i]=best;
        }
        if(c.input.contains("repair_windows")) improveBlocks(y,list,offered,space,target);
        return target;
    }

    // The greedy packing is feasible. Search other packings with group moves and
    // swaps; a temporary overflow is allowed in the search, never in the result.
    void improveBlocks(const Json& y,const vector<Cohort>& cohorts,const vector<int>& offered,
                       vector<int> slack,vector<int>& target) {
        const Json& w=c.input.at("weights");
        int openW=w.at("move_from_open_room"), moveW=w.at("move"), repeatW=w.at("repeated_move");
        int standbyW=w.at("standby_shortfall"), reserveW=w.at("reserve_shortfall");
        int requestW=w.at("unmet_request"), prefW=w.at("outside_preferred"), offerW=w.at("changed_offer");
        int n=cohorts.size(), blocks=c.blocks.size();
        vector<int> base(n),extended(n),fifth(blocks),standby(blocks),reserve(blocks),vacancy(blocks),capacity=slack;
        vector<vector<int>> price(n,vector<int>(blocks)),options(n);
        for(int b=0;b<blocks;++b) {
            string id=c.blocks[b].id;
            standby[b]=y.at("standby_beds").at(id); reserve[b]=y.at("reserve").at(id);
            vacancy[b]=y.at("minimum_vacancy").at(id);
        }
        for(int k=0;k<n;++k) {
            base[k]=target[cohorts[k].members[0]];
            capacity[base[k]]+=cohorts[k].members.size();
            for(int i : cohorts[k].members) {
                if(y.at("year").get<int>()>=c.students[i].first+4) ++extended[k];
                const string& id=c.students[i].id;
                int old=previous[i],preferred=-1;
                const auto& prefs=y.at("preferred_blocks");
                if(prefs.contains(dept[i]) && prefs.at(dept[i]).contains(c.students[i].gender))
                    preferred=c.blockId.at(prefs.at(dept[i]).at(c.students[i].gender).get<string>());
                auto& requests=y.at("building_requests");
                for(int b=0;b<blocks;++b) {
                    int& loss=price[k][b];
                    if(old>=0 && c.rooms[old].block!=b) {
                        loss+=moveW+repeatW*moves[i];
                        if(!y.at("transfers").contains(id) && y.at("beds").value(c.rooms[old].id,c.rooms[old].beds)>0)
                            loss+=openW;
                        if(moves[i]>=c.input.at("max_moves_per_resident").get<int>()) loss+=1000000;
                    }
                    if(preferred>=0 && preferred!=b) loss+=prefW;
                    if(offered[i]>=0 && c.rooms[offered[i]].block!=b) loss+=offerW;
                    if(requests.contains(id)) {
                        const auto& request=requests.at(id);
                        const auto& choices=request.at("blocks");
                        if(find(choices.begin(),choices.end(),c.blocks[b].id)==choices.end())
                            loss+=requestW*request.at("priority").get<int>();
                    }
                }
            }
            fifth[base[k]]+=extended[k];
        }
        for(int k=0;k<n;++k) for(int b=0;b<blocks;++b)
            if(c.blocks[b].gender==cohorts[k].gender && capacity[b]>=(int)cohorts[k].members.size() &&
               (cohorts[k].pin<0 || cohorts[k].pin==b)) options[k].push_back(b);
        auto blockLoss=[&](int b) {
            int empty=slack[b]+vacancy[b];
            return standbyW*max(0,standby[b]-empty)+reserveW*max(0,reserve[b]-empty-fifth[b])
                   +(openW+moveW)*max(0,-slack[b]);
        };
        vector<int> best=base;
        int change=0,bestChange=0;
        auto move=[&](int k,int b) {
            int a=base[k];
            if(a==b) return;
            change+=price[k][b]-price[k][a]-blockLoss(a)-blockLoss(b);
            slack[a]+=cohorts[k].members.size(); slack[b]-=cohorts[k].members.size();
            fifth[a]-=extended[k]; fifth[b]+=extended[k];
            change+=blockLoss(a)+blockLoss(b);
            base[k]=b;
        };
        int trials=n*4000;
        for(int step=0;step<trials;++step) {
            int k=rng()%n, a=base[k], b=options[k][rng()%options[k].size()], j=-1;
            if(a==b) continue;
            if(rng()%2) {
                j=rng()%n;
                if(j==k || base[j]!=b || find(options[j].begin(),options[j].end(),a)==options[j].end()) continue;
            }
            int old=change;
            move(k,b); if(j>=0) move(j,a);
            double temperature=max(0.01,openW*10.0*(1.0-(double)step/trials));
            if(change>old && rng()/4294967296.0>=exp((old-change)/temperature)) {
                if(j>=0) move(j,b);
                move(k,a);
            } else if(change<bestChange && *min_element(slack.begin(),slack.end())>=0) {
                bestChange=change; best=base;
            }
        }
        for(int k=0;k<n;++k) for(int i : cohorts[k].members) target[i]=best[k];
    }
    // Count each unmet wish once per resident, even if two roommates cause it.
    int roomCost(const vector<int>& people) const {
        int total=0;
        for(int i : people) {
            const Survey& a=c.survey[i];
            bool bedtime=false, noise=false, light=false, study=false, same=false, different=false;
            for(int j : people) {
                if(i==j) continue;
                const Survey& b=c.survey[j];
                bool later=a.hour>=0 && b.hour>a.hour;
                if(a.hour>=0 && b.hour>=0 && a.tolerance>=0 && abs(a.hour-b.hour)>a.tolerance) bedtime=true;
                if(b.noise || (later && b.sound)) noise=true;
                if(later && b.light) light=true;
                if(b.hosts) study=true;
                if(dept[i]==dept[j]) same=true; else different=true;
            }
            if(bedtime) total+=a.bedtimeCost;
            if(a.quiet && noise) total+=a.quietCost;
            if(a.dark && light) total+=a.darkCost;
            if(a.privateStudy && study) total+=a.studyCost;
            if((a.company=="same_department" && !same) ||
               (a.company=="different_department" && !different)) total+=a.companyCost;
        }
        return total;
    }
    vector<int> arrange(const Json& y,const vector<int>& active,const vector<int>& fixed) {
        vector<int> offered=c.readRooms(y.value("offered",Json::object()));
        vector<int> beds,space(c.blocks.size());
        vector<vector<int>> doors(c.blocks.size());
        for(int r=0;r<(int)c.rooms.size();++r) {
            const Room& room=c.rooms[r];
            int n=y.at("beds").value(room.id,room.beds);
            beds.push_back(n);
            space[room.block]+=n;
            if(n>0) doors[room.block].push_back(r);
        }
        for(int b=0;b<(int)space.size();++b) space[b]-=y.at("minimum_vacancy").at(c.blocks[b].id).get<int>();

        vector<Group> groups;
        vector<bool> grouped(c.students.size());
        for(const auto& names : y.value("roommate_groups",Json::array())) {
            Group g={};
            for(string id : names) {
                int i=c.studentId.at(id);
                grouped[i]=true;
                g.members.push_back(i);
            }
            groups.push_back(g);
        }
        for(int i : active) if(!grouped[i]) groups.push_back({{i},0,-1,false});
        for(Group& g : groups) {
            g.fixed=-1;
            int pastMoves=0;
            for(int i : g.members) {
                if(fixed[i]>=0) g.fixed=fixed[i];
                if(c.students[i].access) g.access=true;
                pastMoves=max(pastMoves,moves[i]);
            }
            g.priority=10*pastMoves+(g.members.size()>1?5:0);
        }
        vector<int> target=chooseBlocks(y,active,groups,fixed,offered,space);
        stable_sort(groups.begin(),groups.end(),[](const Group& a,const Group& b){
            if((a.fixed>=0)!=(b.fixed>=0)) return a.fixed>=0;
            if(a.access!=b.access) return a.access;
            return a.priority>b.priority;
        });

        const bool ranking=c.input.contains("repair_windows");
        vector<int> repair(c.rooms.size()), left=beds, result(c.students.size(),-1);
        // While a repair is still possible, discourage filling its rooms with new residents.
        for(const auto& job : c.input.value("repair_windows",Json::array()))
            if(y.at("year")<=job.at("last_year"))
                for(string id : job.at("rooms")) ++repair[c.roomId.at(id)];
        vector<vector<int>> occupants(c.rooms.size());
        vector<int> surveyLoss(c.rooms.size());
        map<string,map<int,int>> floorUse;
        auto fits=[&](const Group& g,int r) {
            return r>=0 && c.rooms[r].block==target[g.members[0]] &&
                   left[r]>=(int)g.members.size() && (!g.access || c.rooms[r].access);
        };
        auto place=[&](const Group& g,int r) {
            for(int i : g.members) {
                result[i]=r;
                --left[r];
                if(ranking) {
                    ++floorUse[dept[i]][c.rooms[r].floor];
                    occupants[r].push_back(i);
                }
            }
            if(ranking) surveyLoss[r]=roomCost(occupants[r]);
        };
        vector<Group> waiting;
        for(const Group& g : groups) {
            int r=g.fixed;
            // Binding groups are processed first; their fixed rooms are reserved.
            for(int i : g.members) {
                if(r>=0) break;
                if(fits(g,previous[i])) r=previous[i];
                else if(fits(g,offered[i])) r=offered[i];
            }
            if(r>=0) place(g,r);
            else waiting.push_back(g);
        }
        stable_sort(waiting.begin(),waiting.end(),[](const Group& a,const Group& b){
            if(a.access!=b.access) return a.access;
            return a.members.size()>b.members.size();
        });
        // A secondary starting layout for the search: budget contiguous stretches
        // of open beds to departments in proportion to their incoming population.
        map<string,set<int>> homeFloors;
        vector<string> homeRoom(c.rooms.size());
        vector<int> preceding(c.students.size(),-1);
        int floorPrice=0, orderPrice=0, readyPrice=0, repairPrice=0;
        if(ranking) {
            const auto& w=c.input.at("weights");
            floorPrice=w.at("extra_department_floor"); orderPrice=w.at("intake_order_break");
            readyPrice=w.at("ready_room_shortfall"); repairPrice=w.at("deferred_repair");
            map<pair<string,string>,int> last;
            for(int i : active) if(c.students[i].first==y.at("year")) {
                auto key=make_pair(dept[i],c.students[i].gender);
                if(last.count(key)) preceding[i]=last[key];
                last[key]=i;
            }
            for(int b=0;b<(int)doors.size();++b) {
                map<string,int> sizes;
                int residents=0,capacity=0;
                for(int i : active) if(target[i]==b) {++sizes[dept[i]]; ++residents;}
                if(!residents) continue;
                for(int r : doors[b]) capacity+=beds[r];
                int start=0,used=0;
                auto d=sizes.begin();
                for(int r : doors[b]) {
                    while(next(d)!=sizes.end() && (long long)used*residents>=(long long)(start+d->second)*capacity) {
                        start+=d->second; ++d;
                    }
                    homeRoom[r]=d->first; homeFloors[d->first].insert(c.rooms[r].floor);
                    used+=beds[r];
                }
            }
        }
        for(const Group& g : waiting) {
            int i=g.members[0], best=-1, bestCost=0;
            for(int r : doors[target[i]]) {
                if(!fits(g,r)) continue;
                if(!ranking) { best=r; break; }
                // Pack partly occupied rooms and reuse floors already serving this department.
                int cost=(repairPrice/8)*repair[r]+(left[r]==beds[r]?readyPrice:0);
                if(!floorUse[dept[i]].count(c.rooms[r].floor)) cost+=floorPrice;
                if(!homeFloors[dept[i]].count(c.rooms[r].floor)) cost+=floorPrice;
                if(homeRoom[r]!=dept[i]) cost+=orderPrice;
                int prev=preceding[i]<0?-1:result[preceding[i]];
                if(prev>=0 && prev!=r && (c.rooms[r].floor!=c.rooms[prev].floor ||
                   c.rooms[r].position!=c.rooms[prev].position+1)) cost+=orderPrice;
                if(c.rooms[r].access && !g.access) cost+=2;
                vector<int>& people=occupants[r];
                size_t before=people.size();
                people.insert(people.end(),g.members.begin(),g.members.end());
                cost+=roomCost(people)-surveyLoss[r];
                people.resize(before);
                if(best<0 || cost<bestCost) { best=r; bestCost=cost; }
            }
            if(best<0) throw runtime_error("no suitable room");
            place(g,best);
        }
        if(ranking) improveIntake(y,active,groups,offered,result,occupants);
        return result;
    }
    // Exchange two newcomers from the same department in the same block.
    // Bed counts, floor counts and the move history up to this autumn stay valid.
    void improveIntake(const Json& y,const vector<int>& active,const vector<Group>& groups,
                       const vector<int>& offered,vector<int>& room,vector<vector<int>>& occupants) {
        int year=y.at("year");
        const Json& weights=c.input.at("weights");
        int orderWeight=weights.at("intake_order_break"), offerWeight=weights.at("changed_offer");
        vector<int> before(room.size(),-1), after(room.size(),-1);
        map<string,int> last;
        for(int i : active) {
            if(c.students[i].first!=year) continue;
            string k=dept[i]+"/"+c.students[i].gender;
            if(last.count(k)) { before[i]=last[k]; after[last[k]]=i; }
            last[k]=i;
        }
        map<pair<string,int>,vector<int>> pool;
        for(const Group& g : groups) {
            int i=g.members[0];
            if(g.members.size()==1 && g.fixed<0 && c.students[i].first==year)
                pool[{dept[i],c.rooms[room[i]].block}].push_back(i);
        }
        auto edgeCost=[&](int i) {
            if(i<0 || after[i]<0) return 0;
            int a=room[i], b=room[after[i]];
            if(a==b) return 0;
            if(c.rooms[a].floor==c.rooms[b].floor && c.rooms[a].position+1==c.rooms[b].position) return 0;
            return orderWeight;
        };
        for(auto& entry : pool) {
            vector<int>& ids=entry.second;
            for(int pass=0;pass<6;++pass) {
                bool improved=false;
                shuffle(ids.begin(),ids.end(),rng);
                for(int i : ids) for(int j : ids) {
                    int a=room[i], b=room[j];
                    if(a==b || (c.students[i].access && !c.rooms[b].access) ||
                               (c.students[j].access && !c.rooms[a].access)) continue;
                    // Four order edges can change. Adjacent arrivals share one edge.
                    auto cost=[&]() {
                        int loss=roomCost(occupants[a])+roomCost(occupants[b]);
                        loss+=edgeCost(i)+edgeCost(j);
                        if(before[i]!=j) loss+=edgeCost(before[i]);
                        if(before[j]!=i) loss+=edgeCost(before[j]);
                        if(offered[i]>=0 && room[i]!=offered[i]) loss+=offerWeight;
                        if(offered[j]>=0 && room[j]!=offered[j]) loss+=offerWeight;
                        return loss;
                    };
                    int oldCost=cost();
                    auto first=find(occupants[a].begin(),occupants[a].end(),i);
                    auto second=find(occupants[b].begin(),occupants[b].end(),j);
                    swap(*first,*second);
                    swap(room[i],room[j]);
                    if(cost()<oldCost) improved=true;
                    else {
                        swap(*first,*second);
                        swap(room[i],room[j]);
                    }
                }
                if(!improved) break;
            }
        }
    }
    Json run() {
        Json plan;
        plan["case_id"]=c.input.at("case_id");
        int limit=c.input.value("max_moves_per_resident",100);
        for(const auto& y : c.input.at("years")) {
            int year=y.at("year");
            const auto& transfers=y.at("transfers");
            for(auto it=transfers.begin();it!=transfers.end();++it)
                dept[c.studentId.at(it.key())]=it.value().get<string>();
            vector<int> active;
            for(int i=0;i<(int)c.students.size();++i)
                if(c.students[i].first<=year && year<c.students[i].end) active.push_back(i);
            vector<int> result=c.readRooms(y.at("fixed"));
            if(y.at("fixed").size()!=active.size()) result=arrange(y,active,result);
            Json placements=Json::object();
            for(int i : active) {
                if(previous[i]>=0 && result[i]!=previous[i] && ++moves[i]>limit)
                    throw runtime_error("move limit exceeded");
                placements[c.students[i].id]=c.rooms.at(result[i]).id;
            }
            plan["years"].push_back({{"year",year},{"placements",placements}});
            previous=result;
        }
        return plan;
    }
};
#include "ranking_search.h"

int main(int argc,char** argv) {
    ifstream in(argv[1]);
    Json data;
    in >> data;
    Campus campus(data);
    campus.readSurveys();
    int start=argc>=4 ? stoi(argv[3]) : 0;
    for(int attempt=start;attempt<start+500;++attempt) {
        Json plan;
        if(argc>=5 && string(argv[4])!="-") {
            ifstream checkpoint(argv[4]);
            checkpoint >> plan;
        } else {
            try { plan=Planner(campus,attempt).run(); }
            catch(const runtime_error&) { continue; }
        }
        if(data.contains("repair_windows")) {
            RankingSearch search(campus,plan,start);
            if(argc>=6 && string(argv[5])!="--improve") {
                cerr<<"Supported search option: --improve\n";
                return 1;
            }
            search.optimize(plan);
        }
        ofstream out(argv[2]);
        out<<plan.dump();
        out.close();
        if(!out) return 1;
        cout<<"Generated "<<argv[2]<<" (seed "<<attempt<<")\n";
        return 0;
    }
    cerr<<"No placement found within the search limit\n";
    return 1;
}
