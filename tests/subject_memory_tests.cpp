#include "SubjectMemory.hpp"
#include "Tracking.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>

namespace {
using namespace std::chrono_literals;
using cst::Look;
using cst::LookPtr;

LookPtr blend(std::initializer_list<std::pair<size_t,double>> parts) {
    auto look = std::make_shared<Look>();
    double length = 0;
    for (auto [axis,amount] : parts) length += amount*amount;
    for (auto [axis,amount] : parts) (*look)[axis] += float(amount/std::sqrt(length));
    return look;
}
LookPtr axis(size_t index) { return blend({{index,1}}); }

TEST(SubjectMemory, MatchIsTheMeanOfTheBestTwoViews) {
    cst::SubjectMemory memory;
    EXPECT_DOUBLE_EQ(memory.match(*axis(0)),0);
    memory.remember(axis(0));
    EXPECT_NEAR(memory.match(*axis(0)),1,1e-6);
    memory.remember(axis(1));
    memory.remember(axis(2));
    EXPECT_NEAR(memory.match(*blend({{0,0.8},{1,0.6}})),0.7,1e-6);
}
TEST(SubjectMemory, SkipsNullAndNearDuplicateViews) {
    cst::SubjectMemory memory;
    memory.clear();
    memory.remember(nullptr);
    EXPECT_EQ(memory.revision(),0);
    memory.remember(axis(0));
    EXPECT_FALSE(memory.empty());
    const int revision = memory.revision();
    memory.remember(axis(0));
    memory.remember(blend({{0,0.98},{1,0.2}}));
    EXPECT_EQ(memory.views().size(),1u);
    EXPECT_EQ(memory.revision(),revision);
    memory.remember(blend({{0,0.7},{1,0.7}}));
    EXPECT_EQ(memory.views().size(),2u);
    EXPECT_NE(memory.revision(),revision);
}
TEST(SubjectMemory, FullMemoryDropsTheMostRedundantViewButNeverTheFirst) {
    cst::SubjectMemory memory;
    const auto first = axis(0);
    const auto redundant = blend({{0,0.85},{1,0.53}});
    memory.remember(first);
    memory.remember(redundant);
    for (size_t i=2; i<cst::SubjectMemory::Capacity; ++i) memory.remember(axis(i));
    const auto novel = axis(40);
    memory.remember(novel);
    const auto& views = memory.views();
    ASSERT_EQ(views.size(),cst::SubjectMemory::Capacity);
    EXPECT_EQ(views.front(),first);
    EXPECT_EQ(std::count(views.begin(),views.end(),redundant),0);
    EXPECT_EQ(std::count(views.begin(),views.end(),novel),1);
    // A view that adds less than everything already stored changes nothing.
    const int revision = memory.revision();
    memory.remember(blend({{2,0.8},{3,0.6}}));
    EXPECT_EQ(memory.revision(),revision);
}
TEST(SubjectMemory, RestoreSkipsNullsAndRespectsCapacity) {
    cst::SubjectMemory memory;
    memory.restore({});
    EXPECT_EQ(memory.revision(),0);
    std::vector<LookPtr> saved{nullptr};
    for (size_t i=0; i<20; ++i) saved.push_back(axis(i));
    memory.restore(saved);
    ASSERT_EQ(memory.views().size(),cst::SubjectMemory::Capacity);
    EXPECT_EQ(memory.views().front(),saved[1]);
    const int revision = memory.revision();
    memory.restore(saved);
    EXPECT_EQ(memory.revision(),revision);
    memory.clear();
    EXPECT_TRUE(memory.empty());
    EXPECT_NE(memory.revision(),revision);
}

// A stage seen 8 times a second. People stay as they are until a test changes them.
struct Stage {
    static constexpr auto Frame = 125ms;
    static constexpr double Subject = 0.81; // How well the subject's own looks match.
    const cst::TrackingClock::time_point start = cst::TrackingClock::now();
    cst::TrackingClock::time_point now = start;
    cst::Framing framing;
    std::vector<cst::Detection> people;
    size_t noise = 100;

    // A new look with this match to the subject. Looks sharing a style also resemble each other.
    LookPtr matching(double match, size_t style = 0) {
        const double amount = match/0.9, rest = 1-amount*amount;
        if (++noise >= std::tuple_size_v<Look>) noise = 100;
        if (!style) return blend({{0,amount},{noise,std::sqrt(rest)}});
        return blend({{0,amount},{style,std::sqrt(rest*0.85)},{noise,std::sqrt(rest*0.15)}});
    }
    cst::Detection& person(int track) {
        const auto found = std::find_if(people.begin(),people.end(),[track](auto& p) { return p.track==track; });
        if (found!=people.end()) return *found;
        people.push_back({QRectF(0.1,0.2,0.12,0.45),0.95f});
        people.back().track = track;
        return people.back();
    }
    cst::Detection& enter(int track, double x) {
        auto& p = person(track);
        p.box.moveLeft(x);
        return p;
    }
    void leave(int track) { std::erase_if(people,[track](auto& p) { return p.track==track; }); }
    // Crowd clears the doubt in the same detection that carries the new look.
    void see(int track, double match, size_t style = 0) {
        auto& p = person(track);
        p.look = matching(match,style);
        ++p.lookCount;
        p.doubtful = false;
    }
    void meet(int a, int b) {
        for (int track : {a,b}) person(track).doubtful = person(track).crowded = true;
    }
    void separate(int a, int b) {
        for (int track : {a,b}) person(track).crowded = false;
    }
    void step(int frames = 1) {
        for (int i=0; i<frames; ++i) {
            now += Frame;
            framing.update({now,people,{}});
        }
    }
    // Everyone listed gets a new look every half second.
    void watch(std::chrono::milliseconds duration, std::vector<std::pair<int,double>> looks) {
        for (int i=0; i<duration/Frame; ++i) {
            if (i%4==0) for (auto [track,match] : looks) see(track,match);
            step();
        }
    }
    void lockSubject(int track, double x) {
        enter(track,x);
        see(track,Subject);
        framing.lock(person(track),now);
        watch(3s,{{track,Subject}});
    }
    bool following(int track) {
        return framing.hasTarget(now) && framing.attention().subject==track && framing.target()==person(track).box;
    }
    bool lost() const { return !framing.hasTarget(now) && framing.attention().searching; }
};

TEST(SubjectFollowing, LockStartsTheMemoryOnlyFromACleanLook) {
    Stage stage;
    stage.enter(4,0.3);
    stage.see(4,Stage::Subject);
    const auto chosen = stage.person(4).look;
    stage.framing.lock(stage.person(4),stage.now);
    ASSERT_EQ(stage.framing.memory().views().size(),1u);
    EXPECT_EQ(stage.framing.memory().views().front(),chosen);
    EXPECT_EQ(stage.framing.attention().subject,4);
    stage.person(4).doubtful = true;
    stage.framing.lock(stage.person(4),stage.now);
    EXPECT_TRUE(stage.framing.memory().empty());
    stage.step(4);
    EXPECT_TRUE(stage.framing.memory().empty());
    stage.person(4).crowded = true;
    stage.see(4,Stage::Subject);
    stage.step();
    EXPECT_TRUE(stage.framing.memory().empty());
    stage.person(4).crowded = false;
    stage.see(4,Stage::Subject);
    stage.step();
    EXPECT_EQ(stage.framing.memory().views().size(),1u);
    EXPECT_TRUE(stage.following(4));
    stage.framing.reset();
    EXPECT_TRUE(stage.framing.memory().empty());
    EXPECT_EQ(stage.framing.attention().subject,-1);
    EXPECT_FALSE(stage.framing.attention().searching);
}
TEST(SubjectFollowing, FollowsTheTrackThroughFastMovesAndWeakDetections) {
    Stage stage;
    stage.lockSubject(1,0.1);
    stage.enter(2,0.12);
    stage.enter(1,0.5).confidence = 0.3f;
    stage.step();
    EXPECT_TRUE(stage.following(1));
}
TEST(SubjectFollowing, CrossingWithoutASwitchKeepsTheSubject) {
    Stage stage;
    stage.lockSubject(1,0.3);
    stage.enter(2,0.6);
    stage.watch(1s,{{2,0.25}});
    stage.enter(2,0.33);
    stage.meet(1,2);
    const int revision = stage.framing.memory().revision();
    stage.step(8);
    EXPECT_TRUE(stage.following(1));
    stage.separate(1,2);
    stage.step(4);
    EXPECT_TRUE(stage.following(1));
    EXPECT_EQ(stage.framing.memory().revision(),revision);
    stage.see(1,0.7);
    stage.see(2,0.25);
    stage.step(40);
    EXPECT_TRUE(stage.following(1));
}
TEST(SubjectFollowing, MovesToTheNeighbourWhenTheIdsSwitched) {
    Stage stage;
    stage.lockSubject(1,0.3);
    stage.enter(2,0.6);
    stage.watch(1s,{{2,0.25}});
    stage.meet(1,2);
    stage.step(4);
    stage.separate(1,2);
    stage.see(2,0.75);
    stage.step();
    EXPECT_TRUE(stage.following(1));
    stage.see(1,0.2);
    stage.step();
    EXPECT_TRUE(stage.following(2));
}
TEST(SubjectFollowing, RecoversTheSubjectWhenOnlyTheWrongPersonWasDescribedFirst) {
    Stage stage;
    stage.lockSubject(1,0.3);
    stage.enter(2,0.6);
    stage.watch(1s,{{2,0.25}});
    stage.meet(1,2);
    stage.step(4);
    stage.separate(1,2);
    const int revision = stage.framing.memory().revision();
    stage.see(1,0.2);
    stage.step();
    EXPECT_TRUE(stage.framing.attention().searching);
    EXPECT_EQ(stage.framing.memory().revision(),revision);
    stage.watch(2s,{{1,0.2},{2,0.75}});
    EXPECT_TRUE(stage.following(2));
}
TEST(SubjectFollowing, AClearlyBetterNeighbourOverturnsAnEarlyConfirmation) {
    Stage stage;
    stage.lockSubject(1,0.3);
    stage.enter(2,0.6);
    stage.meet(1,2);
    stage.step(4);
    stage.separate(1,2);
    stage.see(1,0.57);
    stage.step();
    EXPECT_TRUE(stage.following(1));
    stage.see(2,0.78);
    stage.step();
    EXPECT_TRUE(stage.following(2));
}
TEST(SubjectFollowing, AnUncertainLookWaitsForAnotherOne) {
    Stage stage;
    stage.lockSubject(1,0.3);
    stage.enter(2,0.6);
    stage.meet(1,2);
    stage.step(2);
    stage.separate(1,2);
    stage.see(1,0.48);
    stage.step(4);
    EXPECT_TRUE(stage.following(1));
    stage.see(1,0.7);
    stage.step(30);
    EXPECT_TRUE(stage.following(1));
}
TEST(SubjectFollowing, UnverifiedDoubtExpires) {
    Stage stage;
    stage.lockSubject(1,0.3);
    stage.enter(2,0.35);
    stage.meet(1,2);
    stage.step(40);
    EXPECT_TRUE(stage.following(1));
    stage.separate(1,2);
    stage.step(16);
    EXPECT_TRUE(stage.following(1));
    stage.step(16);
    EXPECT_TRUE(stage.lost());
    EXPECT_TRUE(stage.framing.manual());
}
TEST(SubjectFollowing, UncertainLooksDoNotExtendTheDoubt) {
    Stage stage;
    stage.lockSubject(1,0.3);
    stage.enter(2,0.35);
    stage.meet(1,2);
    stage.step(4);
    stage.separate(1,2);
    stage.watch(4s,{{1,0.48}});
    EXPECT_TRUE(stage.lost());
}
TEST(SubjectFollowing, AStrangerInIdenticalColorsIsNotAdopted) {
    Stage stage;
    cst::ClothingColors colors{};
    colors[7] = 1;
    stage.enter(1,0.3).clothing = colors;
    stage.lockSubject(1,0.3);
    stage.leave(1);
    stage.enter(2,0.3).clothing = colors;
    stage.watch(20s,{{2,0.35}});
    EXPECT_TRUE(stage.lost());
    EXPECT_TRUE(stage.framing.manual());
    EXPECT_FALSE(stage.framing.memory().empty());
}
TEST(SubjectFollowing, RecognisesTheSubjectAmongFivePeopleAfterAMinuteAway) {
    Stage stage;
    stage.lockSubject(1,0.1);
    stage.leave(1);
    const std::vector<std::pair<int,double>> others{{2,0.2},{3,0.3},{4,0.45},{5,0.1}};
    for (auto [track,match] : others) stage.enter(track,0.1*track);
    stage.watch(60s,others);
    EXPECT_TRUE(stage.lost());
    EXPECT_TRUE(stage.framing.remembering());
    stage.enter(31,0.8);
    auto everyone = others;
    everyone.push_back({31,0.73});
    stage.watch(500ms,everyone);
    EXPECT_FALSE(stage.framing.hasTarget(stage.now));
    stage.watch(1500ms,everyone);
    EXPECT_TRUE(stage.following(31));
    EXPECT_FALSE(stage.framing.remembering());
}
TEST(SubjectFollowing, LookAlikesKeepTheShotWide) {
    Stage stage;
    stage.lockSubject(1,0.1);
    stage.leave(1);
    stage.enter(2,0.3);
    stage.enter(3,0.6);
    stage.watch(20s,{{2,0.72},{3,0.68}});
    EXPECT_TRUE(stage.lost());
}
TEST(SubjectFollowing, OneGoodLookIsNotEnoughAndACachedLookCountsOnce) {
    Stage stage;
    stage.lockSubject(1,0.1);
    stage.leave(1);
    stage.step(10);
    stage.enter(2,0.3);
    stage.see(2,0.8);
    stage.step(40);
    EXPECT_TRUE(stage.lost());
    stage.see(2,0.8);
    stage.step();
    EXPECT_TRUE(stage.following(2));
}
TEST(SubjectFollowing, TwoQuickLooksMustStillSpanTheConfirmationTime) {
    Stage stage;
    stage.lockSubject(1,0.1);
    stage.leave(1);
    stage.step(40);
    stage.enter(2,0.6);
    for (int i=0; i<4; ++i) { stage.see(2,0.8); stage.step(); }
    EXPECT_TRUE(stage.lost());
    for (int i=0; i<4; ++i) { stage.see(2,0.8); stage.step(); }
    EXPECT_TRUE(stage.following(2));
}
TEST(SubjectFollowing, WaitsBrieflyForPeopleNotYetDescribed) {
    Stage stage;
    stage.lockSubject(1,0.1);
    stage.leave(1);
    stage.step(40);
    stage.enter(2,0.3);
    stage.enter(3,0.6);
    stage.watch(1500ms,{{2,0.75}});
    EXPECT_TRUE(stage.lost());
    stage.watch(1500ms,{{2,0.75}});
    EXPECT_TRUE(stage.following(2));
}
TEST(SubjectFollowing, SomeoneSeenBesideTheSubjectIsNotACandidateUntilDoubtful) {
    Stage stage;
    stage.lockSubject(1,0.1);
    stage.enter(2,0.6);
    stage.watch(2s,{{1,Stage::Subject},{2,0.7}});
    stage.leave(1);
    stage.watch(10s,{{2,0.7}});
    EXPECT_TRUE(stage.lost());
    stage.person(2).doubtful = true;
    stage.step();
    stage.watch(2s,{{2,0.7}});
    EXPECT_TRUE(stage.following(2));
}
TEST(SubjectFollowing, ABriefDropoutKeepsTheTrack) {
    Stage stage;
    stage.lockSubject(1,0.1);
    const auto subject = stage.person(1);
    stage.leave(1);
    stage.step(4);
    EXPECT_FALSE(stage.framing.attention().searching);
    stage.people.push_back(subject);
    stage.step();
    EXPECT_TRUE(stage.following(1));
}
TEST(SubjectFollowing, LearnsALightingChangeOnAnUnbrokenTrack) {
    Stage stage;
    stage.lockSubject(1,0.3);
    const int revision = stage.framing.memory().revision();
    for (int i=0; i<2; ++i) { stage.see(1,0.4,50); stage.step(4); }
    EXPECT_EQ(stage.framing.memory().revision(),revision);
    stage.see(1,0.4,50);
    stage.step(4);
    EXPECT_NE(stage.framing.memory().revision(),revision);
    EXPECT_TRUE(stage.following(1));
    EXPECT_GT(stage.framing.memory().match(*stage.matching(0.4,50)),0.62);
}
TEST(SubjectFollowing, LowLooksThatDisagreeAreNotLearned) {
    Stage stage;
    stage.lockSubject(1,0.3);
    const int revision = stage.framing.memory().revision();
    stage.watch(5s,{{1,0.4}});
    EXPECT_EQ(stage.framing.memory().revision(),revision);
    EXPECT_TRUE(stage.following(1));
}
TEST(SubjectFollowing, AnUnflaggedSwitchToAStrangerIsDroppedAndNeverLearned) {
    Stage stage;
    stage.lockSubject(1,0.3);
    const int revision = stage.framing.memory().revision();
    for (int i=0; i<2; ++i) {
        stage.see(1,0.26,50);
        stage.step(4);
        EXPECT_TRUE(stage.following(1));
        // Everyone should be described while the subject is in question.
        EXPECT_TRUE(stage.framing.attention().searching);
        EXPECT_FALSE(stage.framing.remembering());
    }
    stage.see(1,0.26,50);
    stage.step();
    EXPECT_EQ(stage.framing.attention().subject,-1);
    for (int i=0; i<20; ++i) { stage.see(1,0.26,50); stage.step(4); }
    EXPECT_TRUE(stage.lost());
    EXPECT_TRUE(stage.framing.manual());
    EXPECT_EQ(stage.framing.memory().revision(),revision);
}
TEST(SubjectFollowing, AStrangerWithSomeMiddlingLooksIsNotLearned) {
    Stage stage;
    stage.lockSubject(1,0.3);
    const int revision = stage.framing.memory().revision();
    for (double match : {0.3,0.38,0.38,0.38,0.3,0.38,0.3}) { stage.see(1,match,50); stage.step(4); }
    EXPECT_EQ(stage.framing.attention().subject,-1);
    EXPECT_EQ(stage.framing.memory().revision(),revision);
}
TEST(SubjectFollowing, AnUnflaggedSwitchMovesBackToTheVisibleSubject) {
    for (const bool subjectDescribedFirst : {false,true}) {
        Stage stage;
        stage.lockSubject(1,0.3);
        stage.enter(2,0.6);
        stage.watch(2s,{{1,Stage::Subject},{2,0.26}});
        const int revision = stage.framing.memory().revision();
        stage.see(subjectDescribedFirst ? 2 : 1,subjectDescribedFirst ? 0.75 : 0.26);
        stage.step();
        EXPECT_TRUE(stage.following(1));
        stage.see(subjectDescribedFirst ? 1 : 2,subjectDescribedFirst ? 0.26 : 0.75);
        stage.step();
        EXPECT_TRUE(stage.following(2));
        EXPECT_EQ(stage.framing.memory().revision(),revision);
    }
}
TEST(SubjectFollowing, OnePoorLookDoesNotMoveToAKnownLookAlike) {
    Stage stage;
    stage.lockSubject(1,0.3);
    stage.enter(2,0.6);
    stage.watch(2s,{{1,Stage::Subject},{2,0.68}});
    stage.see(1,0.3);
    stage.see(2,0.68);
    stage.step(4);
    EXPECT_TRUE(stage.following(1));
    stage.watch(1s,{{1,Stage::Subject}});
    EXPECT_TRUE(stage.following(1));
    EXPECT_FALSE(stage.framing.attention().searching);
}
TEST(SubjectFollowing, NoLightingChangeIsLearnedWhileSomeoneElseMatchesBetter) {
    Stage stage;
    stage.lockSubject(1,0.3);
    stage.enter(2,0.6);
    stage.watch(2s,{{1,Stage::Subject},{2,0.26}});
    const int revision = stage.framing.memory().revision();
    for (int i=0; i<5; ++i) { stage.see(1,0.4,50); stage.see(2,0.55); stage.step(4); }
    EXPECT_EQ(stage.framing.memory().revision(),revision);
    stage.see(2,0.75);
    stage.step();
    EXPECT_TRUE(stage.following(2));
}
TEST(SubjectFollowing, SomeoneRuledOutWhoNowClearlyMatchesIsACandidateAgain) {
    Stage stage;
    stage.lockSubject(1,0.1);
    stage.enter(2,0.6);
    stage.watch(2s,{{1,Stage::Subject},{2,0.26}});
    stage.leave(1);
    stage.watch(5s,{{2,0.75}});
    EXPECT_TRUE(stage.following(2));
}
TEST(SubjectFollowing, GoodLooksKeepTheSubjectThroughARecurringDoubt) {
    Stage stage;
    stage.lockSubject(1,0.3);
    stage.enter(2,0.35);
    stage.meet(1,2);
    stage.step(2);
    stage.leave(2);
    stage.separate(1,2);
    stage.leave(2);
    stage.enter(3,0.7);
    for (int i=0; i<40; ++i) {
        const int revision = stage.framing.memory().revision();
        stage.see(1,i<4 ? 0.7 : i==4 ? 0.56 : i%3 ? 0.7 : 0.5);
        stage.step();
        // The confirmations add up, so a middling look is learned again.
        if (i==4) EXPECT_NE(stage.framing.memory().revision(),revision);
        stage.person(1).doubtful = true;
        stage.step(3);
        ASSERT_TRUE(stage.following(1)) << i;
    }
}
TEST(SubjectFollowing, RecurringDoubtDoesNotPreventRecovery) {
    Stage stage;
    stage.lockSubject(1,0.1);
    stage.leave(1);
    stage.step(40);
    stage.enter(2,0.6);
    for (int i=0; i<4; ++i) {
        stage.see(2,0.75);
        stage.step();
        stage.person(2).doubtful = true;
        stage.step(2);
    }
    EXPECT_TRUE(stage.following(2));
}
TEST(SubjectFollowing, AChangedPersonStartsFreshEvidenceAfterARecurringDoubt) {
    Stage stage;
    stage.lockSubject(1,0.1);
    stage.leave(1);
    stage.step(40);
    stage.enter(2,0.6);
    for (double match : {0.8,0.2,0.8}) {
        stage.see(2,match);
        stage.step();
        stage.person(2).doubtful = true;
        stage.step(3);
    }
    EXPECT_TRUE(stage.lost());
}
TEST(SubjectFollowing, MiddlingLooksBetweenPoorOnesAreNotLearned) {
    Stage stage;
    stage.lockSubject(1,0.3);
    const int revision = stage.framing.memory().revision();
    for (double match : {0.3,0.5,0.3,0.5,0.3}) { stage.see(1,match); stage.step(4); }
    EXPECT_EQ(stage.framing.attention().subject,-1);
    EXPECT_EQ(stage.framing.memory().revision(),revision);
}
TEST(SubjectFollowing, AMiddlingLookStillMovesToAClearlyBetterPerson) {
    Stage stage;
    stage.lockSubject(1,0.3);
    stage.enter(2,0.6);
    stage.watch(1s,{{1,Stage::Subject},{2,0.26}});
    stage.see(1,0.5);
    stage.see(2,0.8);
    stage.step();
    EXPECT_TRUE(stage.following(2));
}
// The other person's doubt is all that shows the subject met someone while out of sight.
TEST(SubjectFollowing, ReturningFromAMeetingMustBeVerifiedEvenWithoutDoubt) {
    for (const double match : {0.08,0.4}) for (const bool rivalVisible : {false,true}) {
        Stage stage;
        stage.lockSubject(1,0.3);
        stage.enter(2,0.35);
        stage.watch(1s,{{1,Stage::Subject},{2,0.26}});
        const auto subject = stage.person(1);
        const int revision = stage.framing.memory().revision();
        stage.leave(1);
        stage.person(2).doubtful = true;
        stage.step(5);
        stage.people.push_back(subject);
        stage.see(1,match,50);
        if (rivalVisible) stage.see(2,0.82);
        stage.step();
        if (rivalVisible) EXPECT_TRUE(stage.following(2));
        for (int i=0; !rivalVisible && i<7; ++i) { stage.see(1,match,50); stage.step(4); }
        EXPECT_NE(stage.framing.attention().subject,1) << match;
        EXPECT_EQ(stage.framing.memory().revision(),revision) << match;
    }
}
TEST(SubjectFollowing, AsksForLooksAfterReturningFromAMeeting) {
    Stage stage;
    stage.lockSubject(1,0.3);
    const auto subject = stage.person(1);
    stage.enter(2,0.35).crowded = true;
    stage.leave(1);
    stage.step();
    stage.people.push_back(subject);
    stage.person(2).crowded = false;
    stage.step();
    EXPECT_TRUE(stage.following(1));
    EXPECT_TRUE(stage.framing.attention().searching);
    EXPECT_FALSE(stage.framing.remembering());
    stage.see(1,0.7);
    stage.step(40);
    EXPECT_TRUE(stage.following(1));
    EXPECT_FALSE(stage.framing.attention().searching);
}
TEST(SubjectFollowing, AnInconclusiveLookLimitsTheDoubtEvenInACrowd) {
    for (const double match : {0.44,0.7}) {
        Stage stage;
        stage.lockSubject(1,0.3);
        stage.enter(2,0.35);
        stage.meet(1,2);
        stage.step(4);
        stage.separate(1,2);
        stage.see(1,match);
        stage.step();
        stage.meet(1,2);
        stage.step(16);
        EXPECT_TRUE(stage.following(1));
        stage.step(40);
        EXPECT_EQ(stage.following(1),match>0.55) << match;
        EXPECT_EQ(stage.lost(),match<0.55) << match;
    }
}
TEST(SubjectFollowing, WithoutAMemoryTheTrackKeepsAPersonWhoseBoxChanges) {
    for (const bool manual : {false,true}) {
        Stage stage;
        stage.enter(1,0.4).box = QRectF(0.4,0.2,0.12,0.6);
        if (manual) stage.framing.lock(stage.person(1),stage.now);
        else stage.step();
        stage.person(1).box = QRectF(0.45,0.55,0.12,0.22);
        stage.step(12);
        EXPECT_TRUE(stage.following(1));
        stage.see(1,Stage::Subject);
        stage.step();
        EXPECT_EQ(stage.framing.memory().views().size(),1u);
        EXPECT_EQ(stage.framing.manual(),manual);
    }
}
TEST(SubjectFollowing, WithoutAMemoryAnUnclearTrackGetsNoSpecialTreatment) {
    for (int unclear=0; unclear<3; ++unclear) {
        Stage stage;
        stage.enter(1,0.4).box = QRectF(0.4,0.2,0.12,0.6);
        stage.framing.lock(stage.person(1),stage.now);
        auto& person = stage.person(1);
        person.box = QRectF(0.45,0.55,0.12,0.22);
        if (unclear==0) person.doubtful = true;
        if (unclear==1) person.crowded = true;
        if (unclear==2) person.track = -1;
        stage.step(12);
        EXPECT_FALSE(stage.framing.hasTarget(stage.now)) << unclear;
        EXPECT_TRUE(stage.framing.memory().empty());
    }
}
TEST(SubjectFollowing, AWrongRecoveryIsNotMistakenForALightingChange) {
    Stage stage;
    stage.lockSubject(1,0.3);
    stage.leave(1);
    stage.step(10);
    stage.enter(2,0.35);
    stage.watch(1s,{{2,0.64}});
    ASSERT_TRUE(stage.following(2));
    const int revision = stage.framing.memory().revision();
    for (int i=0; i<4; ++i) { stage.see(2,0.3,50); stage.step(4); }
    EXPECT_TRUE(stage.lost());
    EXPECT_EQ(stage.framing.memory().revision(),revision);
}
TEST(SubjectFollowing, HiddenOrUnclearLooksAreNotLearned) {
    Stage stage;
    stage.lockSubject(1,0.3);
    const int revision = stage.framing.memory().revision();
    stage.person(1).crowded = true;
    stage.watch(2s,{{1,0.6}});
    stage.person(1).crowded = false;
    stage.step(4);
    stage.person(1).confidence = 0.3f;
    stage.watch(2s,{{1,0.6}});
    stage.person(1).confidence = 0.9f;
    stage.step(4);
    EXPECT_EQ(stage.framing.memory().revision(),revision);
    EXPECT_TRUE(stage.following(1));
    stage.see(1,0.6);
    stage.step();
    EXPECT_NE(stage.framing.memory().revision(),revision);
}
TEST(SubjectFollowing, AutomaticModeRemembersTheSubject) {
    Stage stage;
    stage.enter(1,0.1);
    stage.step();
    EXPECT_TRUE(stage.following(1));
    EXPECT_TRUE(stage.framing.memory().empty());
    stage.watch(3s,{{1,Stage::Subject}});
    EXPECT_FALSE(stage.framing.memory().empty());
    stage.leave(1);
    stage.enter(2,0.4);
    stage.enter(3,0.7);
    stage.watch(30s,{{2,0.2},{3,0.3}});
    EXPECT_TRUE(stage.lost());
    EXPECT_TRUE(stage.framing.target().isEmpty());
    stage.enter(9,0.1);
    stage.watch(2s,{{2,0.2},{3,0.3},{9,0.75}});
    EXPECT_TRUE(stage.following(9));
    EXPECT_FALSE(stage.framing.manual());
}
TEST(SubjectFollowing, AutomaticModeAdoptsANewLoneSpeaker) {
    Stage stage;
    stage.enter(1,0.1);
    stage.watch(3s,{{1,Stage::Subject}});
    stage.leave(1);
    stage.enter(2,0.5);
    stage.watch(7s,{{2,0.2}});
    EXPECT_TRUE(stage.lost());
    for (int i=0; i<4; ++i) { stage.see(2,0.2,60); stage.step(4); }
    EXPECT_TRUE(stage.following(2));
    EXPECT_GT(stage.framing.memory().match(*stage.matching(0.2,60)),0.8);
    EXPECT_LT(stage.framing.memory().match(*stage.matching(Stage::Subject)),0.42);
}
TEST(SubjectFollowing, AutomaticModeWaitsWhileSeveralPeopleAreVisible) {
    Stage stage;
    stage.enter(1,0.1);
    stage.watch(3s,{{1,Stage::Subject}});
    stage.leave(1);
    const auto second = stage.enter(2,0.5);
    stage.enter(3,0.7);
    stage.watch(12s,{{2,0.2},{3,0.2}});
    // One missed detection does not make the other person the only speaker.
    stage.leave(2);
    stage.step(2);
    stage.people.push_back(second);
    stage.step();
    EXPECT_TRUE(stage.lost());
}
TEST(SubjectFollowing, ManualModeNeverAdoptsALonePerson) {
    Stage stage;
    stage.lockSubject(1,0.1);
    const auto views = stage.framing.memory().views();
    stage.leave(1);
    stage.enter(2,0.5);
    stage.watch(60s,{{2,0.2}});
    EXPECT_TRUE(stage.lost());
    EXPECT_TRUE(stage.framing.manual());
    EXPECT_EQ(stage.framing.memory().views(),views);
}
TEST(SubjectFollowing, ARestoredLockSearchesWithItsSavedViews) {
    Stage stage;
    auto saved = stage.enter(1,0.1);
    stage.leave(1);
    stage.framing.restoreLock(saved,stage.now,{nullptr,stage.matching(Stage::Subject),stage.matching(Stage::Subject)});
    EXPECT_TRUE(stage.framing.attention().searching);
    EXPECT_EQ(stage.framing.attention().subject,-1);
    EXPECT_EQ(stage.framing.memory().views().size(),2u);
    // The old track number means nothing in a new session.
    stage.enter(1,0.1);
    stage.enter(2,0.6);
    stage.watch(2s,{{1,0.2},{2,0.75}});
    EXPECT_TRUE(stage.following(2));
    EXPECT_TRUE(stage.framing.manual());
}
TEST(SubjectFollowing, WithoutLooksTracksDoNotChangeTheExistingBehaviour) {
    for (const bool manual : {false,true}) {
        Stage stage;
        cst::Framing plain;
        stage.enter(1,0.2);
        if (manual) {
            stage.framing.lock(stage.person(1),stage.now);
            plain.lock(stage.person(1),stage.now);
        }
        for (int i=0; i<120; ++i) {
            if (i<30) stage.enter(1,0.2+i*0.01);
            if (i==30) stage.leave(1);
            if (i==50) stage.enter(2,0.7);
            // While ids are doubtful, position and clothing decide as they always did.
            if (i==90) stage.enter(3,0.68).doubtful = stage.person(2).doubtful = true;
            stage.step();
            auto people = stage.people;
            for (auto& p : people) { p.track = -1; p.doubtful = false; }
            plain.update({stage.now,people,{}});
            ASSERT_EQ(stage.framing.target(),plain.target()) << i;
            ASSERT_EQ(stage.framing.hasTarget(stage.now),plain.hasTarget(stage.now)) << i;
            ASSERT_FALSE(stage.framing.attention().searching);
        }
    }
}
}
