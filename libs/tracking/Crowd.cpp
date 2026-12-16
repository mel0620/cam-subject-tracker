#include "Crowd.hpp"
#include <algorithm>
#include <cmath>
#include <tuple>

namespace cst {
namespace {
using Seconds = std::chrono::duration<double>;
constexpr auto Keep = std::chrono::seconds(2);
constexpr auto SearchRepeat = std::chrono::milliseconds(300);
constexpr auto Refresh = std::chrono::seconds(1);
constexpr auto Episode = std::chrono::seconds(1);
// Boxes are normalized per axis. Cameras here are 16:9, so sideways movement is scaled to match height.
constexpr double Aspect = 16.0/9;
// Distances are in body heights.
constexpr double Reach = 0.7, ReachGrowth = 0.5, MaxReach = 1.7;
constexpr double Leap = 0.45; // About a body width. A longer jump may be someone else.
constexpr double MaxCoast = 1.0; // Seconds an unseen person is assumed to keep walking.
constexpr double MaxSpeed = 0.65;
constexpr double MinScale = 0.45;
constexpr double SteadyWidth = 0.25; // A larger change of width is a gesture.
constexpr double OverlapWeight = 0.45, DistanceWeight = 0.35, ColorWeight = 0.20, ScaleWeight = 0.20;
constexpr double MinMatch = 0.05, SureMatch = 0.12, ClearMargin = 0.15;
constexpr double Touching = 0.25; // Share of the smaller box.
constexpr int Established = 3;    // Sightings before an unseen person can hide behind others.

double area(QRectF box) { return box.width()*box.height(); }
double overlapRatio(QRectF a, QRectF b) {
    const double overlap = area(a.intersected(b));
    const double total = area(a)+area(b)-overlap;
    return total > 0 ? overlap/total : 0;
}
double coverage(QRectF a, QRectF b) {
    const double smaller = std::min(area(a),area(b));
    return smaller > 0 ? area(a.intersected(b))/smaller : 0;
}
double colorMatch(const std::optional<ClothingColors>& a, const std::optional<ClothingColors>& b) {
    if (!a || !b) return 0.5;
    double similarity = 0;
    for (size_t i=0; i<a->size(); ++i) similarity += std::min((*a)[i],(*b)[i]);
    return similarity;
}
double shared(double nearEdge, double farEdge) {
    if (nearEdge > 0 && farEdge > 0) return std::min(nearEdge,farEdge);
    if (nearEdge < 0 && farEdge < 0) return std::max(nearEdge,farEdge);
    return 0;
}
// A raised or extended arm moves one edge. Walking moves both.
QPointF movement(QRectF from, QRectF to) {
    return {shared(to.left()-from.left(),to.right()-from.right()),
            shared(to.top()-from.top(),to.bottom()-from.bottom())};
}
double distance(QRectF from, QRectF to) {
    const auto moved = movement(from,to);
    return std::hypot(moved.x()*Aspect,moved.y())/std::max({from.height(),to.height(),0.01});
}
QRectF between(QRectF a, QRectF b, double part) {
    const auto mix = [part](double from, double to) { return from+(to-from)*part; };
    return {mix(a.x(),b.x()),mix(a.y(),b.y()),mix(a.width(),b.width()),mix(a.height(),b.height())};
}
}
void Crowd::Track::doubt(TrackingClock::time_point now) {
    // A look can settle the doubt while the cause is still there. That is one situation, not several.
    if (!doubtful && now-contested > Episode) doubted = now;
    doubtful = true;
    contested = now;
}
const Crowd::Track* Crowd::find(int id) const {
    const auto found = std::find_if(tracks_.begin(),tracks_.end(),[id](const auto& track) { return track.id==id; });
    return id<0 || found==tracks_.end() ? nullptr : &*found;
}
void Crowd::update(std::vector<Detection>& people, TrackingClock::time_point now) {
    if (now < last_) for (auto& track : tracks_) {
        // Keep every interval as it was when the clock steps back.
        for (auto* time : {&track.seen,&track.described,&track.doubted,&track.contested}) *time += now-last_;
    }
    const auto previousUpdate = std::min(last_,now);
    last_ = now;
    std::erase_if(tracks_,[now](const auto& track) { return now-track.seen > Keep; });

    const size_t known = tracks_.size();
    std::vector<QRectF> before;
    std::vector<double> reach;
    std::vector<bool> absent;
    for (auto& track : tracks_) {
        const double age = Seconds(now-track.seen).count();
        before.push_back(track.place);
        track.place = track.box.translated(track.velocity*std::min(age,MaxCoast));
        reach.push_back(std::min(Reach+ReachGrowth*age,MaxReach));
        absent.push_back(track.seen < previousUpdate);
        track.crowded = false;
    }
    // People may stop or turn back while unseen, so the last sighting counts too.
    const auto gap = [&](size_t t, const Detection& person) {
        return std::min(distance(tracks_[t].place,person.box),distance(tracks_[t].box,person.box));
    };
    const auto score = [&](size_t t, const Detection& person) {
        const auto& track = tracks_[t];
        const double scale = person.box.height()/std::max(track.box.height(),0.01);
        if (gap(t,person) > reach[t] || scale < MinScale || scale > 1/MinScale) return 0.0;
        const auto closeness = [&](QRectF from) { return std::max(0.0,1-distance(from,person.box)/reach[t]); };
        return OverlapWeight*overlapRatio(track.place,person.box) +
            DistanceWeight*std::max(closeness(track.place),0.5*closeness(track.box)) +
            ColorWeight*colorMatch(track.clothing,person.clothing) - ScaleWeight*std::abs(std::log(scale));
    };
    struct Pair { double score; size_t track, person; };
    std::vector<Pair> pairs, matches;
    for (size_t p=0; p<people.size(); ++p) {
        auto& person = people[p];
        person.track = -1;
        person.look.reset();
        person.lookCount = 0;
        person.doubtful = person.crowded = false;
        for (size_t t=0; t<known; ++t)
            if (const double value = score(t,person); value >= MinMatch) pairs.push_back({value,t,p});
    }
    std::stable_sort(pairs.begin(),pairs.end(),[](const auto& a, const auto& b) { return a.score>b.score; });
    constexpr size_t None = size_t(-1);
    std::vector<size_t> owner(people.size(),None);
    std::vector<bool> matched(known);
    for (const auto& pair : pairs) {
        if (matched[pair.track] || owner[pair.person]!=None) continue;
        matched[pair.track] = true;
        owner[pair.person] = pair.track;
        matches.push_back(pair);
    }
    for (size_t p=0; p<people.size(); ++p) {
        const auto& person = people[p];
        if (owner[p]!=None || person.confidence < SelectableConfidence) continue;
        Track track;
        track.id = nextId_++;
        track.box = track.place = person.box;
        track.clothing = person.clothing;
        // This may be a person who was hidden, under a new id.
        for (size_t t=0; t<known; ++t)
            if (tracks_[t].doubtful && (absent[t] || !matched[t]) && gap(t,person) <= reach[t]) track.doubt(now);
        owner[p] = tracks_.size();
        before.push_back(person.box);
        tracks_.push_back(std::move(track));
    }
    for (const auto& match : matches) {
        if (match.score < SureMatch || gap(match.track,people[match.person]) > Leap) tracks_[match.track].doubt(now);
        for (const auto& other : pairs) {
            if (other.score <= match.score-ClearMargin ||
                (other.track==match.track) == (other.person==match.person)) continue;
            tracks_[match.track].doubt(now);
            if (other.track!=match.track) tracks_[other.track].doubt(now);
            else if (owner[other.person]!=None) tracks_[owner[other.person]].doubt(now);
        }
    }
    for (const auto& match : matches) {
        auto& track = tracks_[match.track];
        const auto& box = people[match.person].box;
        const double elapsed = Seconds(now-track.seen).count();
        // A gesture says nothing about walking, so it leaves the speed alone.
        if (elapsed > 0.02 && std::abs(box.width()-track.box.width()) < SteadyWidth*track.box.width()) {
            track.velocity = track.velocity*0.5 + movement(track.box,box)/elapsed*0.5;
            track.velocity.setX(std::clamp(track.velocity.x(),-MaxSpeed,MaxSpeed));
            track.velocity.setY(std::clamp(track.velocity.y(),-MaxSpeed,MaxSpeed));
        }
        track.box = track.place = box;
    }
    for (size_t p=0; p<people.size(); ++p) {
        if (owner[p]==None) continue;
        auto& track = tracks_[owner[p]];
        track.seen = now;
        ++track.sightings;
        track.near.clear();
    }
    for (size_t a=0; a<tracks_.size(); ++a) for (size_t b=a+1; b<tracks_.size(); ++b) {
        auto& first = tracks_[a];
        auto& second = tracks_[b];
        // A box that flickered once is not a person who can be hiding here.
        const auto present = [now](const Track& track) { return track.seen==now || track.sightings>=Established; };
        if (!present(first) || !present(second)) continue;
        bool met = coverage(first.place,second.place) > Touching;
        if (met) first.crowded = second.crowded = true;
        // An unseen person may have stopped where they were last seen instead.
        met = met || coverage(first.box,second.box) > Touching;
        if (met) {
            first.near.push_back(second.id);
            second.near.push_back(first.id);
        }
        // Fast people or a slow detector can put a whole crossing between two updates.
        for (const double part : {0.25,0.5,0.75})
            met = met || coverage(between(before[a],first.place,part),between(before[b],second.place,part)) > Touching;
        if (met) {
            first.doubt(now);
            second.doubt(now);
        }
    }
    // Someone lost beside another person may still be behind them, wherever the prediction went.
    // Until they show up, the visible box could turn into theirs at any moment.
    for (const auto& hidden : tracks_) {
        if (hidden.seen==now || hidden.sightings<Established) continue;
        for (auto& track : tracks_)
            if (track.seen==now && std::find(hidden.near.begin(),hidden.near.end(),track.id)!=hidden.near.end()) track.doubt(now);
    }
    for (size_t p=0; p<people.size(); ++p) for (size_t q=0; q<people.size(); ++q) {
        // Too weak to be followed, but still enough to spoil a look.
        if (owner[p]!=None || p==q || coverage(people[p].box,people[q].box) <= Touching) continue;
        people[p].crowded = people[q].crowded = true;
        if (owner[q]!=None) tracks_[owner[q]].crowded = true;
    }
    for (size_t p=0; p<people.size(); ++p) {
        if (owner[p]==None) continue;
        auto& person = people[p];
        auto& track = tracks_[owner[p]];
        if (!track.crowded && person.clothing && person.confidence >= SelectableConfidence) {
            if (!track.clothing) track.clothing = person.clothing;
            for (size_t i=0; i<track.clothing->size(); ++i)
                (*track.clothing)[i] = 0.8f*(*track.clothing)[i] + 0.2f*(*person.clothing)[i];
        }
        person.track = track.id;
        person.look = track.look;
        person.lookCount = track.lookCount;
        person.doubtful = track.doubtful;
        person.crowded = track.crowded;
    }
}
std::vector<int> Crowd::wanted(const std::vector<Detection>& people, const Attention& attention,
                               TrackingClock::time_point now, int limit) const {
    const auto* subject = find(attention.subject);
    const bool unsure = subject && subject->doubtful;
    using Choice = std::tuple<int,TrackingClock::time_point,int,int>; // urgency, last described, id, index
    std::vector<Choice> choices;
    for (int i=0; i<int(people.size()); ++i) {
        const auto& person = people[size_t(i)];
        const auto* track = find(person.track);
        if (!track || person.crowded || person.confidence < SelectableConfidence) continue;
        const auto waited = now-track->described;
        int urgency;
        if (track==subject && unsure) urgency = 0;
        else if (attention.searching && waited >= SearchRepeat) urgency = 1;
        else if (unsure && (track->doubtful || track->described < subject->doubted)) urgency = 1;
        else if (!track->look && waited >= Refresh) urgency = 2;
        else if (track==subject && waited >= Refresh) urgency = 3;
        else continue;
        choices.emplace_back(urgency,track->described,track->id,i);
    }
    std::sort(choices.begin(),choices.end());
    std::vector<int> result;
    for (const auto& choice : choices) {
        if (int(result.size()) >= limit) break;
        result.push_back(std::get<3>(choice));
    }
    return result;
}
void Crowd::learn(Detection& person, LookPtr look, TrackingClock::time_point now) {
    const auto track = std::find_if(tracks_.begin(),tracks_.end(),[&](const auto& t) { return t.id==person.track; });
    if (track==tracks_.end()) return;
    track->described = now;
    if (!look) return;
    track->look = std::move(look);
    ++track->lookCount;
    // A look that mixes two people, or predates their meeting, cannot settle who is who.
    if (!track->crowded && now >= track->contested) track->doubtful = false;
    person.look = track->look;
    person.lookCount = track->lookCount;
    person.doubtful = track->doubtful;
}
}
