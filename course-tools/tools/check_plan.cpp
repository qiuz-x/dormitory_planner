#include "vendor/json.hpp"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

using Json = nlohmann::json;
using std::string;
using Placements = std::map<string, string>;
using Plan = std::map<int, Placements>;

static void require(bool holds, const string &reason) {
    if (!holds) throw std::runtime_error(reason);
}

static Json read_json(const char *path, bool limit_answer = false) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    require(stream.good(), "Cannot open file");
    if (limit_answer) require(stream.tellg() <= 4 * 1024 * 1024, "Answer exceeds 4 MiB");
    stream.seekg(0);
    std::vector<std::set<string>> keys;
    return Json::parse(stream, [&](int depth, Json::parse_event_t event, Json &value) {
        require(depth < 64, "JSON nesting too deep");
        if (event == Json::parse_event_t::object_start) keys.emplace_back();
        if (event == Json::parse_event_t::key) require(keys.back().insert(value.get<string>()).second, "Duplicate JSON key");
        if (event == Json::parse_event_t::object_end) keys.pop_back();
        return true;
    });
}

static Plan read_plan(const Json &answer, const Json &scenario) {
    require(answer.at("case_id") == scenario.at("case_id"), "Wrong case_id");
    const auto &years = answer.at("years");
    require(years.is_array() && years.size() == scenario.at("years").size(), "Wrong number of planning years");
    Plan plan;
    for (const auto &row : years) {
        const auto &y = row.at("year");
        require(y.is_number_integer() && y >= 1000 && y <= 9999, "Invalid year");
        const auto &p = row.at("placements");
        require(p.is_object(), "placements must be an object");
        require(plan.emplace(y.get<int>(), p.get<Placements>()).second, "Duplicate year");
    }
    for (const auto &year : scenario.at("years"))
        require(plan.count(year.at("year").get<int>()), "Missing planning year");
    return plan;
}

struct Door {
    string block, floor;
    int suite, position;
};

struct Survey {
    int sleep_hour = -1, bedtime_tolerance = -1;
    bool late_light = false, late_sound = false, night_noise = false, hosts_study = false;
    bool dark = false, quiet = false, private_study = false, keep_roommate = false;
    string company, priority;

    explicit Survey(const Json &r) {
        sleep_hour = r.value("sleep_hour", -1);
        bedtime_tolerance = r.value("bedtime_tolerance", -1);
        const auto activity = r.value("late_activity", string{});
        late_light = activity == "light" || activity == "both";
        late_sound = activity == "sound" || activity == "both";
        night_noise = r.value("night_noise", false);
        hosts_study = r.value("hosts_study", false);
        dark = r.value("dark", false);
        quiet = r.value("quiet", false);
        private_study = r.value("private_study", false);
        keep_roommate = r.value("keep_roommate", false);
        company = r.value("academic_company", string{});
        priority = r.value("priority", string{});
    }
};

using Households = std::map<string, std::vector<string>>;

static Households households(const Placements &placements) {
    Households result;
    for (const auto &entry : placements) result[entry.second].push_back(entry.first);
    return result;
}

static void count_room_preferences(const std::map<string, Survey> &survey, int multiplier,
        const Placements &current, const Placements &previous, const std::map<string, int> &beds,
        const std::map<string, string> &department, std::set<string> &previously_unhappy,
        std::map<string, long long> &counts) {
    const auto before = households(previous);
    for (const auto &room : households(current)) {
        for (const auto &sid : room.second) {
            const auto response = survey.find(sid);
            if (response == survey.end()) continue;
            const auto &own = response->second;
            bool light = false, sound = false, group_study = false, same = false, other = false;
            bool schedule_mismatch = false;
            for (const auto &mate : room.second) {
                if (sid == mate) continue;
                if (department.at(mate) == department.at(sid)) same = true;
                else other = true;
                const auto entry = survey.find(mate);
                if (entry == survey.end()) continue;
                const auto &m = entry->second;
                if (own.bedtime_tolerance >= 0 && own.sleep_hour >= 0 && m.sleep_hour >= 0)
                    schedule_mismatch |= std::abs(m.sleep_hour - own.sleep_hour) > own.bedtime_tolerance;
                bool later = own.sleep_hour >= 0 && m.sleep_hour > own.sleep_hour;
                light |= later && m.late_light;
                sound |= (later && m.late_sound) || m.night_noise;
                group_study |= m.hosts_study;
            }
            bool lost = false;
            const auto old = previous.find(sid);
            if (own.keep_roommate && old != previous.end() && beds.at(old->second) == 0) {
                bool present = false, together = false;
                for (const auto &mate : before.at(old->second)) {
                    const auto now = current.find(mate);
                    if (mate == sid || now == current.end()) continue;
                    present = true;
                    together |= now->second == room.first;
                }
                lost = present && !together;
            }
            bool unhappy = false;
            auto miss = [&](bool condition, const char *wish, const char *term) {
                if (condition) {
                    counts[term] += own.priority == wish ? multiplier : 1;
                    unhappy = true;
                }
            };
            miss(schedule_mismatch, "bedtime_tolerance", "bedtime_mismatch");
            miss(own.dark && light, "dark", "dark_conflict");
            miss(own.quiet && sound, "quiet", "quiet_conflict");
            miss(own.private_study && group_study, "private_study", "study_conflict");
            miss((own.company == "same_department" && !same) ||
                 (own.company == "different_department" && !other), "academic_company", "academic_mismatch");
            miss(lost, "keep_roommate", "lost_roommate");
            if (unhappy && !previously_unhappy.insert(sid).second) ++counts["repeat_dissatisfaction"];
        }
    }
}

static long long evaluate(const Json &sc, const Plan &plan, bool measure_loss, std::map<string, long long> &counts) {
    const auto &students = sc.at("students"), &rooms = sc.at("rooms"), &buildings = sc.at("buildings");
    const Json no_weights;
    const auto &weights = measure_loss ? sc.at("weights") : no_weights;
    const bool track_floors = weights.contains("extra_department_floor");
    const bool track_order = weights.contains("intake_order_break");
    std::map<string, Door> doors;
    if (track_floors || track_order || weights.contains("peer_distance")) {
        for (auto b = buildings.begin(); b != buildings.end(); ++b) {
            const auto &floors = b.value().at("floors");
            for (auto f = floors.begin(); f != floors.end(); ++f) {
                int position = 0, suite_index = 0;
                for (const auto &suite : f.value()) {
                    for (const auto &room : suite)
                        doors.emplace(room.get<string>(), Door{b.key(), f.key(), suite_index, position++});
                    ++suite_index;
                }
            }
        }
    }
    std::set<string> needs_access, accessible, previously_unhappy;
    if (sc.contains("needs_step_free")) {
        needs_access = sc.at("needs_step_free").get<std::set<string>>();
        accessible = sc.at("step_free_rooms").get<std::set<string>>();
    }
    std::map<string, Survey> survey;
    if (measure_loss && sc.contains("resident_survey")) {
        const auto &responses = sc.at("resident_survey");
        for (auto r = responses.begin(); r != responses.end(); ++r) survey.emplace(r.key(), Survey(r.value()));
    }
    const int move_limit = sc.value("max_moves_per_resident", -1);
    auto previous = (measure_loss || move_limit >= 0) ? sc.at("previous").get<Placements>() : Placements{};
    std::map<string, string> department;
    std::map<string, int> moves;
    std::set<string> completed_repairs;
    for (auto it = students.begin(); it != students.end(); ++it)
        department[it.key()] = it.value().at("department").get<string>();

    for (const auto &autumn : sc.at("years")) {
        const int year = autumn.at("year");
        const auto &current = plan.at(year);
        const auto &limits = autumn.at("beds"), &pins = autumn.at("pinned_blocks");
        const auto &fixed = autumn.at("fixed");
        const auto &transfers = autumn.at("transfers");
        for (auto t = transfers.begin(); t != transfers.end(); ++t)
            department[t.key()] = t.value().get<string>();
        std::map<string, int> occupied, population, extended, open;
        std::map<string, std::set<string>> sites;
        std::map<std::pair<string, string>, std::set<string>> department_floors;
        std::map<std::pair<string, string>, string> last_intake_room;
        int annual_moves = 0;
        std::map<string, int> beds;
        for (auto r = rooms.begin(); r != rooms.end(); ++r) {
            int installed = sc.contains("room_capacity") ? sc.at("room_capacity").value(r.key(), 4) : 4;
            beds[r.key()] = limits.value(r.key(), installed);
            open[r.value().get<string>()] += beds.at(r.key());
        }
        size_t active = 0;
        for (auto person = students.begin(); person != students.end(); ++person) {
            const auto &sid = person.key();
            const auto &p = person.value();
            const int first = p.at("first_year");
            if (year < first || year >= p.at("end_year").get<int>()) continue;
            ++active;
            const auto match = current.find(sid);
            require(match != current.end(), "Missing resident " + sid + " in " + std::to_string(year));
            const auto &room = match->second;
            require(rooms.contains(room), "Unknown room for " + sid);
            const string block = rooms.at(room), gender = p.at("gender");
            const auto &dept = department.at(sid);
            require(buildings.at(block).at("gender") == gender, "Ineligible block for " + sid);
            require(!needs_access.count(sid) || accessible.count(room), "Step-free room required for " + sid);
            require(++occupied[room] <= beds.at(room), "Closed or overfull room " + room);
            require(!fixed.contains(sid) || fixed.at(sid) == room, "Broken room pin for " + sid);
            require(!pins.contains(dept) || !pins.at(dept).contains(gender) || pins.at(dept).at(gender) == block,
                    "Broken block pin for " + dept);
            sites[dept].insert(block);
            population[block]++;
            if (previous.count(sid) && previous.at(sid) != room) {
                const int resident_moves = ++moves[sid];
                require(move_limit < 0 || resident_moves <= move_limit,
                        "Move limit exceeded for " + sid + " in " + std::to_string(year));
                ++annual_moves;
                if (measure_loss) {
                    counts["repeated_move"] += resident_moves - 1;
                    if (weights.contains("move_from_open_room") && !transfers.contains(sid)
                            && beds.at(previous.at(sid)) > 0)
                        counts["move_from_open_room"]++;
                    if (weights.contains("building_move") && rooms.at(previous.at(sid)) != block)
                        counts["building_move"]++;
                }
            }
            if (!measure_loss) continue;
            if (track_floors) department_floors[{dept, block}].insert(doors.at(room).floor);
            if (track_order && year == first) {
                auto &last = last_intake_room[{dept, gender}];
                if (!last.empty() && last != room) {
                    const auto &a = doors.at(last), &b = doors.at(room);
                    if (a.block != b.block || a.floor != b.floor || b.position != a.position + 1)
                        ++counts["intake_order_break"];
                }
                last = room;
            }
            if (year >= first + 4) extended[block]++;
            if (weights.contains("temporary_bed_year") && buildings.at(block).at("temporary").get<bool>())
                counts["temporary_bed_year"]++;
            if (autumn.contains("offered") && autumn.at("offered").contains(sid)
                    && autumn.at("offered").at(sid) != room) counts["changed_offer"]++;
            if (autumn.contains("building_requests") && autumn.at("building_requests").contains(sid)) {
                const auto &request = autumn.at("building_requests").at(sid);
                const auto &choices = request.at("blocks");
                if (std::find(choices.begin(), choices.end(), block) == choices.end())
                    counts["unmet_request"] += request.at("priority").get<int>();
            }
            const auto &preferred = autumn.at("preferred_blocks");
            if (preferred.contains(dept) && preferred.at(dept).contains(gender) && preferred.at(dept).at(gender) != block)
                counts["outside_preferred"]++;
        }
        require(current.size() == active, "Unknown or inactive resident in " + std::to_string(year));
        if (autumn.contains("roommate_groups")) {
            for (const auto &group : autumn.at("roommate_groups")) {
                const auto &first = group.at(0).get<string>();
                for (const auto &member : group) {
                    const auto sid = member.get<string>();
                    require(current.at(first) == current.at(sid), "Office roommate group split in " +
                            std::to_string(year) + ": " + first + " and " + sid);
                }
            }
        }
        for (const auto &d : sites)
            require(d.second.size() <= sc.at("max_department_buildings").get<size_t>(), "Department too dispersed: " + d.first);
        for (auto b = buildings.begin(); b != buildings.end(); ++b) {
            const auto &block = b.key();
            require(open[block] - population[block] >= autumn.at("minimum_vacancy").at(block).get<int>(),
                    "Vacancy floor missed in " + block);
        }
        if (!survey.empty())
            count_room_preferences(survey, sc.at("survey_priority_multiplier"), current, previous,
                                   beds, department, previously_unhappy, counts);
        if (weights.contains("peer_distance")) {
            for (const auto &pair : sc.at("peer_links")) {
                const auto left = current.find(pair.at(0).get<string>()), right = current.find(pair.at(1).get<string>());
                if (left == current.end() || right == current.end()) continue;
                const auto &a = doors.at(left->second), &b = doors.at(right->second);
                if (a.block != b.block) counts["peer_distance"] += 3;
                else if (a.floor != b.floor) counts["peer_distance"] += 2;
                else if (a.suite != b.suite) ++counts["peer_distance"];
            }
        }
        if (measure_loss || move_limit >= 0) previous = current;
        if (!measure_loss) continue;
        if (weights.contains("deferred_repair")) {
            for (const auto &job : sc.at("repair_windows")) {
                if (year < job.at("first_year") || year > job.at("last_year")) continue;
                bool available = true;
                for (const auto &room : job.at("rooms"))
                    if (occupied[room.get<string>()] != 0) available = false;
                if (available) completed_repairs.insert(job.at("id").get<string>());
            }
        }
        counts["move"] += annual_moves;
        if (weights.contains("move_overload"))
            counts["move_overload"] += std::max(0, annual_moves - autumn.at("move_budget").get<int>());
        for (const auto &entry : department_floors)
            counts["extra_department_floor"] += static_cast<int>(entry.second.size()) - 1;
        std::map<string, int> ready_rooms;
        if (weights.contains("ready_room_shortfall")) {
            for (const auto &room : beds) {
                if (room.second >= 3 && occupied[room.first] == 0)
                    ready_rooms[rooms.at(room.first).get<string>()]++;
            }
        }
        for (auto b = buildings.begin(); b != buildings.end(); ++b) {
            const auto &block = b.key();
            int empty = open[block] - population[block];
            if (weights.contains("standby_shortfall"))
                counts["standby_shortfall"] += std::max(0, autumn.at("standby_beds").at(block).get<int>() - empty);
            if (population[block] && b.value().at("temporary").get<bool>()) counts["temporary_block_year"]++;
            if (weights.contains("ready_room_shortfall"))
                counts["ready_room_shortfall"] += std::max(0, autumn.at("ready_room_target").at(block).get<int>() - ready_rooms[block]);
            counts["reserve_shortfall"] += std::max(0, autumn.at("reserve").at(block).get<int>() - empty - extended[block]);
        }
    }
    long long total = 0;
    if (weights.contains("deferred_repair"))
        counts["deferred_repair"] = sc.at("repair_windows").size() - completed_repairs.size();
    for (auto w = weights.begin(); w != weights.end(); ++w)
        total += counts[w.key()] * w.value().get<int>();
    return total;
}

// UOJ supplies its grading key as a third path. Local runs always show the loss breakdown.
int main(int argc, char **argv) {
    if (argc != 3 && argc != 4) {
        std::cerr << "Usage: check_plan SCENARIO.json PLAN.json\n";
        return 2;
    }
    Json sc;
    string mode = "competition";
    try {
        sc = read_json(argv[1]);
        if (argc == 4) {
            mode = read_json(argv[3]).at("mode").get<string>();
            require(mode == "placement" || mode == "competition", "Invalid staff grading mode");
        }
    } catch (const std::exception &error) {
        // UOJ treats an empty checker response as a judge failure. A diagnostic
        // with an unrecognized first word would instead give the student zero.
        if (argc == 3) std::cerr << "Cannot read checker input: " << error.what() << "\n";
        return 2;
    }
    try {
        const auto plan = read_plan(read_json(argv[2], true), sc);
        std::map<string, long long> counts;
        const auto cost = evaluate(sc, plan, mode == "competition", counts);
        if (mode == "placement") {
            std::cerr << "ok Feasible plan\n";
        } else {
            // UOJ retains the first 100 characters of checker feedback.
            const auto &weights = sc.at("weights");
            std::cerr << "ok penalty=" << cost
                      << " mv=" << counts.at("move") << " rep=" << counts.at("repeated_move")
                      << " res=" << counts.at("reserve_shortfall");
            if (weights.contains("temporary_bed_year")) std::cerr << " tmp=" << counts.at("temporary_bed_year");
            std::cerr << " pref=" << counts.at("outside_preferred");
            if (weights.contains("temporary_block_year")) std::cerr << " rent=" << counts.at("temporary_block_year");
            if (weights.contains("unmet_request")) std::cerr << " survey=" << counts.at("unmet_request");
            if (weights.contains("changed_offer")) std::cerr << " revised=" << counts.at("changed_offer");
            if (weights.contains("move_from_open_room")) std::cerr << " open=" << counts.at("move_from_open_room");
            if (weights.contains("building_move")) std::cerr << " bm=" << counts.at("building_move");
            if (weights.contains("move_overload")) std::cerr << " ov=" << counts.at("move_overload");
            if (weights.contains("ready_room_shortfall")) std::cerr << " rr=" << counts.at("ready_room_shortfall");
            if (weights.contains("extra_department_floor")) std::cerr << " fl=" << counts.at("extra_department_floor");
            if (weights.contains("deferred_repair")) std::cerr << " jobs=" << counts.at("deferred_repair");
            for (const auto *term : {"standby_shortfall", "intake_order_break", "peer_distance", "dark_conflict",
                                     "quiet_conflict", "bedtime_mismatch", "study_conflict", "academic_mismatch", "lost_roommate",
                                     "repeat_dissatisfaction"})
                if (weights.contains(term)) std::cerr << " " << term << "=" << counts.at(term);
            std::cerr << "\n";
        }
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "wrong answer " << error.what() << "\n";
        return 1;
    }
}
