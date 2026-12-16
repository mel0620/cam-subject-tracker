// Who the subject is once there is a memory of them. The track number says who is who from
// one frame to the next, and looks settle it whenever the track is doubtful or lost.
#include "Tracking.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace cst {
namespace {
using namespace std::chrono_literals;
// Same person: median 0.73, worst 10% 0.59. Someone else: median 0.26, top 1% 0.59.
constexpr double StrongMatch = 0.62;
constexpr double GoodMatch = 0.55;
constexpr double LearnMatch = 0.45;
constexpr double Mismatch = 0.42;
constexpr double Unlike = 0.35; // Never the subject in new light, which would still match a little.
constexpr double SteadyMatch = 0.20;
constexpr double Lead = 0.08;
constexpr double SameUnfamiliarLook = 0.60;
constexpr size_t RecentLooks = 6;
constexpr size_t UnfamiliarLooks = 3;
constexpr int UnlikeLooks = 3;
constexpr int Trusted = 3;
constexpr auto DoubtLimit = 2500ms;
constexpr auto DoubtEpisode = 1s;
constexpr auto RecentLook = 2s;
constexpr auto JustMet = 2s;
constexpr auto DescribeWait = 1500ms;
constexpr auto StrangerMemory = 3s;
constexpr auto ForgetTrack = 30s;
constexpr auto ForgetSubject = 8s;
constexpr auto AloneFor = 1500ms;

const Detection* find(const std::vector<Detection>& people, int track) {
    const auto found = std::find_if(people.begin(),people.end(),[track](const auto& p) { return p.track==track; });
    return track<0 || found==people.end() ? nullptr : &*found;
}
}
double Framing::Person::match() const {
    return matches.empty() ? 0 : std::accumulate(matches.begin(),matches.end(),0.0)/matches.size();
}
// Ids can switch unnoticed, so someone who looked different beside the subject but matches now counts again.
bool Framing::Person::ruledOut() const {
    return stranger && (beside < 0 || beside >= Mismatch || match() < StrongMatch);
}
void Framing::settle() {
    unfamiliar_.clear();
    unlike_ = 0;
}
void Framing::forgetPeople() {
    people_.clear();
    settle();
    waiting_ = alone_ = {};
    subjectTrack_ = -1;
    searching_ = unverified_ = absent_ = asking_ = false;
    met_ = {};
    trust_ = 0;
}
// Called while the memory is empty, with the person chosen by the operator or by position.
void Framing::trackSubject(const Detection& subject) {
    subjectTrack_ = subject.track;
    if (subject.track<0 || !subject.look || subject.doubtful || subject.crowded) return;
    forgetPeople();
    memory_.remember(subject.look);
    subjectTrack_ = subject.track;
    people_[subject.track].lookCount = subject.lookCount;
    trust_ = Trusted;
}
void Framing::updateRemembered(const TrackingResult& result) {
    if (result.time <= lastSeen_) return;
    const auto* subject = searching_ ? nullptr : find(result.people,subjectTrack_);
    if (subject) {
        if (subject->doubtful || subject->crowded) met_ = result.time;
        if (absent_ && (unverified_ || result.time-met_ < JustMet)) {
            // Whoever came back under this id may be the person the subject met.
            suspect(result.time);
            people_[subject->track].matches.clear();
            trust_ = 0;
            settle();
        }
        if (subject->doubtful) {
            suspect(result.time);
            // One meeting can raise the doubt again after every look. Confirmations still add up.
            if (result.time-people_[subject->track].lastDoubt > DoubtEpisode) trust_ = 0;
            settle();
        }
        // Nobody can be described in a crowd, so only a look that left it open starts the clock there.
        if (unverified_ && subject->crowded && !inconclusive_) separated_ = result.time;
    } else if (std::any_of(result.people.begin(),result.people.end(),[](const auto& p) { return p.doubtful || p.crowded; })) {
        met_ = result.time;
    }
    absent_ = !subject;
    observe(result);
    if (!searching_) follow(result);
    if (searching_) search(result);
    asking_ = !unfamiliar_.empty() || (unverified_ && subject && !subject->doubtful);
}
void Framing::suspect(TrackingClock::time_point time) {
    if (unverified_) return;
    unverified_ = true;
    inconclusive_ = false;
    separated_ = time;
}
void Framing::observe(const TrackingResult& result) {
    for (const auto& detection : result.people) {
        if (detection.track < 0) continue;
        auto& p = people_[detection.track];
        const auto away = p.seen==TrackingClock::time_point{} ? TrackingClock::duration{} : result.time-p.seen;
        p.seen = result.time;
        if (away > Hold || (detection.doubtful && result.time-p.lastDoubt > DoubtEpisode)) p.matches.clear();
        if (detection.doubtful || away > StrangerMemory) {
            p.stranger = false;
            p.beside = -1;
        }
        if (detection.doubtful) {
            p.lastDoubt = result.time;
            p.unsettled = true;
            p.contender |= unverified_;
        }
        // A look from before a doubt, or taken in a crowd, says nothing about this person.
        p.newLook = detection.look && detection.lookCount!=p.lookCount && !detection.doubtful && !detection.crowded;
        p.lookCount = detection.lookCount;
        if (!p.newLook) continue;
        const double match = memory_.match(*detection.look);
        if (std::exchange(p.unsettled,false) && std::abs(match-p.match()) > SteadyMatch) p.matches.clear();
        if (p.matches.empty()) p.firstLook = result.time;
        p.lastLook = result.time;
        p.matches.push_back(match);
        if (p.matches.size() > RecentLooks) p.matches.erase(p.matches.begin());
    }
    std::erase_if(people_,[&result](const auto& entry) { return result.time-entry.second.seen > ForgetTrack; });
}
void Framing::follow(const TrackingResult& result) {
    const auto* subject = find(result.people,subjectTrack_);
    if (!subject) {
        if (result.time-lastSeen_ > Hold) lose();
        return;
    }
    const auto& own = people_.at(subject->track);
    const bool contenderSeen = std::any_of(result.people.begin(),result.people.end(),[this](const auto& other) {
        if (other.track<0 || other.track==subjectTrack_) return false;
        const auto& p = people_.at(other.track);
        return p.contender && p.newLook;
    });
    if (!own.matches.empty() && !own.unsettled && (contenderSeen || (own.newLook && unverified_))) {
        verify(result,*subject);
        if (subjectTrack_!=subject->track) return;
    }
    if (!own.matches.empty() && !unverified_) {
        question(result,*subject);
        if (subjectTrack_!=subject->track) return;
    }
    if (unverified_ && result.time-separated_ > DoubtLimit) { lose(); return; }
    person_ = subject->box;
    lastSeen_ = result.time;
    if (own.newLook && !unverified_) learn(*subject);
    if (unverified_ || trust_<Trusted || !unfamiliar_.empty()) return;
    for (const auto& other : result.people) {
        if (other.track<0 || other.track==subjectTrack_ || other.doubtful) continue;
        auto& p = people_.at(other.track);
        p.stranger = true;
        p.contender = false;
        if (!p.matches.empty()) p.beside = p.match();
    }
}
// Compares the subject's track with everyone who may have switched ids with it.
void Framing::verify(const TrackingResult& result, const Detection& subject) {
    const auto& own = people_.at(subject.track);
    if (own.matches.back() < GoodMatch) {
        if (const auto* person = switched(result,own.matches.back())) { take(*person,result.time); return; }
    }
    const Detection* rival{};
    double rivalMatch = 0, runnerUp = 0;
    for (const auto& other : result.people) {
        if (other.track<0 || other.track==subject.track) continue;
        const auto& p = people_.at(other.track);
        if (p.stranger) continue;
        if (p.match() <= rivalMatch) { runnerUp = std::max(runnerUp,p.match()); continue; }
        rival = &other;
        runnerUp = std::exchange(rivalMatch,p.match());
    }
    const bool beaten = rivalMatch >= GoodMatch && rivalMatch-own.match() >= Lead;
    // A weak detection is often half hidden, so its poor match proves nothing.
    const bool mismatch = unverified_ && own.matches.back() < Mismatch && subject.confidence >= SelectableConfidence;
    if (beaten && rivalMatch >= StrongMatch && rivalMatch-runnerUp >= Lead && rival->confidence >= SelectableConfidence) take(*rival,result.time);
    else if (beaten || mismatch) lose();
    else if (unverified_ && own.matches.back() >= GoodMatch && own.match() >= rivalMatch) unverified_ = false;
    else inconclusive_ = true;
}
// An id can also switch without any doubt, so even a trusted track has to keep matching.
void Framing::question(const TrackingResult& result, const Detection& subject) {
    const auto& own = people_.at(subject.track);
    const double match = own.matches.back();
    if (own.newLook && subject.confidence >= SelectableConfidence) {
        if (match >= GoodMatch) settle();
        else if (match < LearnMatch) {
            if (std::any_of(unfamiliar_.begin(),unfamiliar_.end(),[&subject](const auto& look) {
                return similarity(*look,*subject.look) < SameUnfamiliarLook;
            })) unfamiliar_.clear();
            if (unfamiliar_.size() >= UnfamiliarLooks) unfamiliar_.erase(unfamiliar_.begin());
            unfamiliar_.push_back(subject.look);
            unlike_ += match < Unlike;
            if (trust_ < Trusted && match < Mismatch) {
                suspect(result.time);
                inconclusive_ = true;
                trust_ = 0;
            }
        }
    }
    if (match < GoodMatch) {
        if (const auto* person = switched(result,match)) { take(*person,result.time); return; }
    }
    const bool lasting = unfamiliar_.size() >= UnfamiliarLooks;
    if (unlike_ >= UnlikeLooks) {
        // The switch was never noticed, so what was known about the others may be wrong too.
        for (auto& [track,p] : people_) {
            if (track==subject.track || p.beside >= GoodMatch) continue;
            p.stranger = false;
            p.beside = -1;
            p.matches.clear();
        }
        lose();
        return;
    }
    if (unverified_ || trust_<Trusted || unlike_ || !lasting ||
        std::any_of(result.people.begin(),result.people.end(),[&](const auto& other) {
            if (other.track<0 || other.track==subject.track) return false;
            const auto& p = people_.at(other.track);
            return !p.matches.empty() && p.matches.back() > match;
        })) return;
    // Middling matches that agree on an unbroken track mean the stage lighting changed.
    for (auto& look : unfamiliar_) memory_.remember(std::move(look));
    settle();
}
// The one person who clearly is the subject, judged by their latest look alone because ids may have
// switched since the one before. Someone who always resembled the subject proves nothing.
const Detection* Framing::switched(const TrackingResult& result, double ownMatch) const {
    const Detection* best{};
    double bestMatch = 0, runnerUp = ownMatch;
    for (const auto& other : result.people) {
        if (other.track<0 || other.track==subjectTrack_) continue;
        const auto& p = people_.at(other.track);
        if (p.matches.empty() || result.time-p.lastLook > RecentLook) continue;
        const double match = p.matches.back();
        if (match <= bestMatch) { runnerUp = std::max(runnerUp,match); continue; }
        runnerUp = std::max(runnerUp,bestMatch);
        bestMatch = match;
        best = &other;
    }
    if (!best || bestMatch < StrongMatch || bestMatch-runnerUp < Lead) return nullptr;
    const auto& p = people_.at(best->track);
    return best->confidence < SelectableConfidence || (p.stranger && p.beside >= GoodMatch) ? nullptr : best;
}
void Framing::learn(const Detection& subject) {
    const double match = people_.at(subject.track).matches.back();
    if (match >= GoodMatch) trust_ = std::min(trust_+1,Trusted);
    if (subject.confidence < SelectableConfidence || match < LearnMatch || !unfamiliar_.empty()) return;
    // Right after a crossing or recovery the person could still be wrong, so learn only the obvious.
    if (trust_>=Trusted || match>=StrongMatch) memory_.remember(subject.look);
}
void Framing::search(const TrackingResult& result) {
    const auto age = result.time-lastSeen_;
    if (!manual_ && age > 3s) person_ = {};
    const Detection* best{};
    double bestMatch = 0, runnerUp = 0;
    bool undescribed{};
    for (const auto& detection : result.people) {
        if (detection.track < 0) continue;
        const auto& p = people_.at(detection.track);
        if (p.matches.empty()) {
            undescribed |= !p.ruledOut() && detection.confidence >= SelectableConfidence;
            continue;
        }
        if (p.match() > bestMatch) {
            runnerUp = std::exchange(bestMatch,p.match());
            best = &detection;
        } else {
            runnerUp = std::max(runnerUp,p.match());
        }
    }
    const auto waiting = std::exchange(waiting_,{});
    const auto clear = [&] {
        if (!best || bestMatch < StrongMatch || bestMatch-runnerUp < Lead) return false;
        const auto& p = people_.at(best->track);
        if (p.ruledOut() || p.unsettled || best->crowded || best->confidence < SelectableConfidence || p.matches.size() < 2) return false;
        const QPointF moved = best->box.center()-person_.center();
        const bool far = person_.isEmpty() || std::hypot(moved.x(),moved.y()) > 0.20;
        return p.lastLook-p.firstLook >= (age > 4s || far ? 750ms : 350ms);
    };
    if (!clear()) { adoptLoneSpeaker(result); return; }
    if (undescribed) {
        // Someone not yet described could match even better.
        waiting_ = waiting.track==best->track ? waiting : Since{best->track,result.time};
        if (result.time-waiting_.time < DescribeWait) return;
    }
    take(*best,result.time);
}
// In automatic mode the remembered person may have left for good and someone new is speaking.
void Framing::adoptLoneSpeaker(const TrackingResult& result) {
    const Detection* only{};
    for (const auto& detection : result.people) {
        if (detection.confidence < SelectableConfidence) continue;
        if (only) { alone_ = {}; return; }
        only = &detection;
    }
    if (manual_ || !only || only->track<0) return;
    if (alone_.track!=only->track) alone_ = {only->track,result.time};
    if (result.time-lastSeen_ < ForgetSubject || result.time-alone_.time < AloneFor) return;
    const auto& p = people_.at(only->track);
    if (!p.ruledOut() && (p.matches.size()<2 || p.match()>=Mismatch)) return;
    memory_.clear();
    forgetPeople();
    person_ = only->box;
    lastSeen_ = result.time;
    trackSubject(*only);
}
void Framing::take(const Detection& person, TrackingClock::time_point time) {
    subjectTrack_ = person.track;
    auto& p = people_.at(person.track);
    p.stranger = p.contender = false;
    p.beside = -1;
    searching_ = unverified_ = false;
    trust_ = 0;
    settle();
    waiting_ = alone_ = {};
    person_ = person.box;
    lastSeen_ = time;
    goalsSeeded_ = false;
}
void Framing::lose() {
    subjectTrack_ = -1;
    searching_ = true;
    unverified_ = false;
    trust_ = 0;
    settle();
    waiting_ = alone_ = {};
}
}
