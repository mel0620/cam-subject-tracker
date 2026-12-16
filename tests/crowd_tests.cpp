#include "Crowd.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <map>
#include <random>
#include <set>

namespace {
using namespace std::chrono_literals;
using cst::Attention;
using cst::Detection;
constexpr auto Cycle = 125ms;
constexpr double Width = 0.11, Height = 0.48;

cst::ClothingColors clothes(int bin) {
    cst::ClothingColors colors{};
    colors[size_t(bin)] = 1;
    return colors;
}
cst::LookPtr someLook() {
    auto look = std::make_shared<cst::Look>();
    (*look)[0] = 1;
    return look;
}
Detection person(double x, int bin = 3, float confidence = 0.9f) {
    return {QRectF(x-Width/2,0.25,Width,Height),confidence,clothes(bin)};
}
struct Scene {
    cst::Crowd crowd;
    cst::TrackingClock::time_point now = cst::TrackingClock::time_point{} + 1h;
    std::mt19937 random;
    std::vector<Detection> people;
    explicit Scene(unsigned seed = 7) : random(seed) {}

    void at(cst::TrackingClock::duration step, std::vector<Detection> next) {
        now += step;
        std::uniform_real_distribution<double> jitter(-0.003,0.003);
        for (auto& p : next) p.box.adjust(jitter(random),jitter(random),jitter(random),jitter(random));
        people = std::move(next);
        crowd.update(people,now);
    }
    void step(std::vector<Detection> next) { at(Cycle,std::move(next)); }
    void hold(const std::vector<Detection>& next, int cycles) { for (int i=0; i<cycles; ++i) step(next); }
    std::vector<int> wanted(Attention attention = {}, int limit = 2) const {
        return crowd.wanted(people,attention,now,limit);
    }
    void learn(int i) { crowd.learn(people[size_t(i)],someLook(),now); }
    void learnAll() { for (int i=0; i<int(people.size()); ++i) learn(i); }
    // One detector cycle as the app runs it.
    std::vector<int> describe(Attention attention, int limit = 2) {
        const auto picked = wanted(attention,limit);
        for (int i : picked) learn(i);
        return picked;
    }
    bool anyDoubt() const { return std::any_of(people.begin(),people.end(),[](const auto& p) { return p.doubtful; }); }
};

TEST(Crowd, PeopleWalkingApartKeepTheirIds) {
    Scene scene;
    scene.step({person(0.40),person(0.60)});
    const int left = scene.people[0].track, right = scene.people[1].track;
    EXPECT_GE(left,0);
    EXPECT_GE(right,0);
    EXPECT_NE(left,right);
    for (int i=1; i<=20; ++i) {
        // The detector orders people by confidence, so their order changes.
        const auto a = person(0.40-i*0.015), b = person(0.60+i*0.015);
        scene.step(i%2 ? std::vector{b,a} : std::vector{a,b});
        EXPECT_EQ(scene.people[i%2 ? 1 : 0].track,left);
        EXPECT_EQ(scene.people[i%2 ? 0 : 1].track,right);
        EXPECT_FALSE(scene.anyDoubt());
        EXPECT_FALSE(scene.people[0].crowded);
    }
}
TEST(Crowd, CrossingWhileBothStayVisibleKeepsIdsAndRaisesDoubt) {
    Scene scene;
    int left = -1, right = -1;
    bool crowded = false;
    for (int i=0; i<=24; ++i) {
        auto a = person(0.30+i*0.0166,3), b = person(0.70-i*0.0166,48);
        a.box.translate(0,0.12);
        scene.step({a,b});
        if (i==0) { left=scene.people[0].track; right=scene.people[1].track; }
        crowded |= scene.people[0].crowded && scene.people[1].crowded;
    }
    EXPECT_TRUE(crowded);
    EXPECT_EQ(scene.people[0].track,left);
    EXPECT_EQ(scene.people[1].track,right);
    EXPECT_TRUE(scene.people[0].doubtful);
    EXPECT_TRUE(scene.people[1].doubtful);
    EXPECT_FALSE(scene.people[0].crowded);
    EXPECT_FALSE(scene.people[1].crowded);
}
// Walks two people through each other. Only the nearer one is detected while they overlap.
void crossHidden(Scene& scene, int firstColor, int secondColor, double speed, int& left, int& right) {
    left = right = -1;
    for (int i=0; ; ++i) {
        const double a = 0.30+i*speed, b = 0.70-i*speed;
        if (a > 0.71) break;
        std::vector<Detection> people{person(a,firstColor),person(b,secondColor)};
        if (std::abs(a-b) < Width*0.6) people.erase(people.begin());
        scene.step(people);
        if (i==0) { left=scene.people[0].track; right=scene.people[1].track; }
        if (people.size()==1) {
            EXPECT_TRUE(scene.people[0].crowded) << i;
            EXPECT_TRUE(scene.people[0].doubtful) << i;
            EXPECT_TRUE(scene.wanted({left,false}).empty()) << i;
        }
    }
}
TEST(Crowd, HiddenCrossingLeavesBothPeopleInDoubt) {
    // At 0.008 per cycle the farther person is hidden for about a second.
    for (const double speed : {0.008,0.0166,0.025}) for (unsigned seed=1; seed<=20; ++seed) {
        Scene scene(seed);
        int left, right;
        crossHidden(scene,3,48,speed,left,right);
        ASSERT_EQ(scene.people.size(),2u);
        EXPECT_EQ(scene.people[0].track,left);
        EXPECT_EQ(scene.people[1].track,right);
        EXPECT_TRUE(scene.people[0].doubtful);
        EXPECT_TRUE(scene.people[1].doubtful);
    }
}
TEST(Crowd, HiddenCrossingInTheSameClothesIsNeverSilent) {
    for (const double speed : {0.008,0.0166,0.025}) for (unsigned seed=1; seed<=20; ++seed) {
        Scene scene(seed);
        int left, right;
        crossHidden(scene,3,3,speed,left,right);
        ASSERT_EQ(scene.people.size(),2u);
        EXPECT_NE(scene.people[0].track,scene.people[1].track);
        EXPECT_TRUE(scene.people[0].doubtful);
        EXPECT_TRUE(scene.people[1].doubtful);
    }
}
TEST(Crowd, PersonWhoStopsBehindAnotherAndTurnsBackIsInDoubt) {
    for (int hidden=4; hidden<=24; hidden+=4) {
        Scene scene;
        for (int i=0; i<12; ++i) scene.step({person(0.60,3),person(0.36+i*0.0166,3)});
        scene.hold({person(0.60,3)},hidden);
        EXPECT_TRUE(scene.people[0].doubtful) << hidden;
        for (int i=0; i<8; ++i) scene.step({person(0.60,3),person(0.53-i*0.0166,3)});
        EXPECT_TRUE(scene.people[0].doubtful) << hidden;
        EXPECT_TRUE(scene.people[1].doubtful) << hidden;
        EXPECT_NE(scene.people[0].track,scene.people[1].track);
    }
}
TEST(Crowd, MergedBoxLeavesBothPeopleInDoubt) {
    Scene scene;
    for (int i=0; i<10; ++i) scene.step({person(0.40+i*0.006),person(0.60-i*0.006)});
    const QRectF both = person(0.46).box.united(person(0.54).box);
    for (int i=0; i<6; ++i) {
        scene.step({{both,0.9f,clothes(3)}});
        EXPECT_TRUE(scene.people[0].crowded);
    }
    for (int i=0; i<8; ++i) scene.step({person(0.44-i*0.01),person(0.56+i*0.01)});
    EXPECT_NE(scene.people[0].track,scene.people[1].track);
    EXPECT_TRUE(scene.people[0].doubtful);
    EXPECT_TRUE(scene.people[1].doubtful);
}
TEST(Crowd, CrossingBetweenTwoSamplesIsNoticed) {
    Scene scene;
    for (int i=0; i<10; ++i) scene.step({person(0.30+i*0.0166),person(0.70-i*0.0166)});
    scene.at(750ms,{person(0.58),person(0.42)});
    EXPECT_TRUE(scene.people[0].doubtful);
    EXPECT_TRUE(scene.people[1].doubtful);
}
TEST(Crowd, BriefMissKeepsTheIdWithoutDoubt) {
    for (const double speed : {0.0,0.0166,0.03}) for (int missed=1; missed<=6; ++missed) {
        Scene scene;
        double x = 0.15;
        for (int i=0; i<10; ++i) scene.step({person(x+=speed)});
        const int id = scene.people[0].track;
        for (int i=0; i<missed; ++i) { x+=speed; scene.step({}); }
        scene.step({person(x+=speed)});
        EXPECT_EQ(scene.people[0].track,id) << speed << ' ' << missed;
        EXPECT_FALSE(scene.people[0].doubtful) << speed << ' ' << missed;
        EXPECT_FALSE(scene.people[0].crowded);
    }
}
TEST(Crowd, LonePersonTurningAndWalkingBackIsNeverInDoubt) {
    for (unsigned seed=1; seed<=20; ++seed) {
        Scene scene(seed);
        int id = -1;
        double x = 0.3;
        std::uniform_int_distribution<int> chance(0,9);
        for (int i=0; i<240; ++i) {
            x += (i/20)%2 ? -0.02 : 0.02;
            // Turning around shows the other side of the clothes.
            auto p = person(x,(i/20)%2 ? 3 : 48);
            if (i && chance(scene.random)==0) { scene.step({}); continue; }
            scene.step({p});
            if (id<0) id=scene.people[0].track;
            ASSERT_EQ(scene.people[0].track,id) << seed << ' ' << i;
            ASSERT_FALSE(scene.people[0].doubtful) << seed << ' ' << i;
        }
    }
}
TEST(Crowd, GestureThatWidensTheBoxKeepsTheIdWithoutDoubt) {
    Scene scene;
    scene.hold({person(0.5)},8);
    const int id = scene.people[0].track;
    auto wide = person(0.5), tall = person(0.5);
    wide.box.setWidth(Width*2.2);
    tall.box.setTop(0.08);
    for (int repeat=0; repeat<3; ++repeat) for (const auto& pose : {wide,person(0.5),tall,person(0.5)}) {
        for (int i=0; i<6; ++i) {
            scene.step({pose});
            EXPECT_EQ(scene.people[0].track,id);
            EXPECT_FALSE(scene.people[0].doubtful);
            EXPECT_FALSE(scene.people[0].crowded);
        }
        scene.step({});
    }
}
TEST(Crowd, NewArrivalGetsANewIdWithoutDisturbingOthers) {
    Scene scene;
    scene.hold({person(0.3)},8);
    const int id = scene.people[0].track;
    scene.step({person(0.8),person(0.3)});
    EXPECT_EQ(scene.people[1].track,id);
    EXPECT_GE(scene.people[0].track,0);
    EXPECT_NE(scene.people[0].track,id);
    EXPECT_FALSE(scene.anyDoubt());
}
TEST(Crowd, ArrivalBesideAHiddenDoubtfulPersonIsInDoubt) {
    Scene scene;
    for (int i=0; i<12; ++i) scene.step({person(0.60),person(0.36+i*0.0166)});
    const int hidden = scene.people[1].track;
    scene.hold({person(0.60)},4);
    // Two people come out where only one went in.
    scene.step({person(0.60),person(0.72),person(0.48)});
    std::set<int> ids;
    for (const auto& p : scene.people) { ids.insert(p.track); EXPECT_TRUE(p.doubtful); }
    EXPECT_EQ(ids.size(),3u);
    EXPECT_TRUE(ids.contains(hidden));
}
TEST(Crowd, WeakDetectionsOnlyContinueAnExistingTrack) {
    Scene scene;
    scene.hold({person(0.3,3,0.35f)},4);
    EXPECT_EQ(scene.people[0].track,-1);
    EXPECT_TRUE(scene.wanted({-1,true}).empty());
    scene.step({person(0.3)});
    const int id = scene.people[0].track;
    EXPECT_GE(id,0);
    scene.step({person(0.3,3,0.30f),person(0.8,3,0.30f)});
    EXPECT_EQ(scene.people[0].track,id);
    EXPECT_EQ(scene.people[1].track,-1);
    EXPECT_FALSE(scene.anyDoubt());
    EXPECT_TRUE(scene.wanted({id,true}).empty());
}
TEST(Crowd, IdsExpireAndAreNeverReused) {
    Scene scene;
    scene.hold({person(0.3)},4);
    const int first = scene.people[0].track;
    scene.hold({},12);
    scene.step({person(0.3)});
    EXPECT_EQ(scene.people[0].track,first);
    scene.hold({},20);
    scene.step({person(0.3)});
    EXPECT_GT(scene.people[0].track,first);
    EXPECT_FALSE(scene.people[0].doubtful);
}
TEST(Crowd, SameClothesSideBySideStaySeparate) {
    for (unsigned seed=1; seed<=20; ++seed) {
        Scene scene(seed);
        scene.step({person(0.40),person(0.52),person(0.64)});
        const std::array ids{scene.people[0].track,scene.people[1].track,scene.people[2].track};
        std::uniform_int_distribution<int> any(0,8);
        for (int i=0; i<80; ++i) {
            std::vector<Detection> next{person(0.40),person(0.52),person(0.64)};
            const int missing = any(scene.random);
            if (missing<3) next.erase(next.begin()+missing);
            scene.step(next);
            for (size_t p=0, slot=0; p<3; ++p) {
                if (int(p)==missing) continue;
                ASSERT_EQ(scene.people[slot].track,ids[p]);
                ASSERT_FALSE(scene.people[slot++].doubtful);
            }
        }
    }
}
TEST(Crowd, LearnStoresTheLookOnTheTrack) {
    Scene scene;
    scene.step({person(0.3)});
    EXPECT_FALSE(scene.people[0].look);
    const auto look = someLook();
    scene.crowd.learn(scene.people[0],look,scene.now);
    EXPECT_EQ(scene.people[0].look,look);
    EXPECT_EQ(scene.people[0].lookCount,1);
    scene.step({person(0.3)});
    EXPECT_EQ(scene.people[0].look,look);
    EXPECT_EQ(scene.people[0].lookCount,1);
    scene.crowd.learn(scene.people[0],nullptr,scene.now);
    EXPECT_EQ(scene.people[0].look,look);
    EXPECT_EQ(scene.people[0].lookCount,1);
    Detection stranger = person(0.8);
    scene.crowd.learn(stranger,look,scene.now);
    EXPECT_FALSE(stranger.look);
    EXPECT_EQ(stranger.lookCount,0);
}
TEST(Crowd, LearnClearsDoubtOnlyAfterSeparation) {
    Scene scene;
    scene.hold({person(0.45),person(0.52)},3);
    ASSERT_TRUE(scene.people[0].crowded);
    scene.learnAll();
    EXPECT_TRUE(scene.people[0].doubtful);
    for (int i=1; i<=6; ++i) scene.step({person(0.45-i*0.015),person(0.52+i*0.015)});
    EXPECT_FALSE(scene.people[0].crowded);
    EXPECT_TRUE(scene.people[0].doubtful);
    EXPECT_TRUE(scene.people[1].doubtful);
    // A look from before they met says nothing about who is who now.
    scene.crowd.learn(scene.people[0],someLook(),scene.now-5s);
    EXPECT_TRUE(scene.people[0].doubtful);
    scene.learn(0);
    EXPECT_FALSE(scene.people[0].doubtful);
    scene.step({person(0.36),person(0.61)});
    EXPECT_FALSE(scene.people[0].doubtful);
    EXPECT_TRUE(scene.people[1].doubtful);
}
TEST(Crowd, PersonStillHiddenRaisesDoubtAgainAfterEachLook) {
    Scene scene;
    for (int i=0; i<12; ++i) scene.step({person(0.60,48),person(0.36+i*0.0166)});
    const int subject = scene.people[0].track;
    // The hidden person stays behind the subject, who walks away from the predicted place.
    int looks = 0;
    for (int i=1; i<=15; ++i) {
        scene.step({person(0.60-i*0.02,48)});
        ASSERT_EQ(scene.people[0].track,subject);
        EXPECT_TRUE(scene.people[0].doubtful) << i;
        for (int picked : scene.describe({subject,false})) { EXPECT_FALSE(scene.people[size_t(picked)].doubtful); ++looks; }
    }
    EXPECT_GT(looks,4);
    // Once the hidden person is forgotten, one look settles it for good.
    for (int i=0; i<4; ++i) { scene.step({person(0.30,48)}); scene.describe({subject,false}); }
    scene.step({person(0.30,48)});
    EXPECT_FALSE(scene.people[0].doubtful);
}
TEST(Crowd, WeakOverlapOnlyPostponesTheLook) {
    Scene scene;
    scene.hold({person(0.50),person(0.56,3,0.35f)},3);
    EXPECT_EQ(scene.people[1].track,-1);
    EXPECT_TRUE(scene.people[0].crowded);
    EXPECT_FALSE(scene.people[0].doubtful);
    EXPECT_TRUE(scene.wanted({scene.people[0].track,false}).empty());
}
TEST(Crowd, DescribesADoubtfulSubjectFirst) {
    Scene scene;
    scene.hold({person(0.10),person(0.39),person(0.58),person(0.90)},2);
    scene.learnAll();
    const int subject = scene.people[2].track;
    scene.step({person(0.10),person(0.42),person(0.55),person(0.90)});
    scene.step({person(0.10),person(0.45),person(0.52),person(0.90)});
    ASSERT_TRUE(scene.people[2].crowded);
    // The subject is still crowded, so the people who are clear go first.
    EXPECT_EQ(scene.wanted({subject,false}),(std::vector{0,3}));
    scene.step({person(0.10),person(0.42),person(0.55),person(0.90)});
    scene.step({person(0.10),person(0.39),person(0.58),person(0.90)});
    ASSERT_TRUE(scene.people[2].doubtful);
    ASSERT_FALSE(scene.people[2].crowded);
    const auto picked = scene.wanted({subject,false},4);
    ASSERT_FALSE(picked.empty());
    EXPECT_EQ(picked[0],2);
    EXPECT_EQ(scene.wanted({subject,false},1),std::vector{2});
    EXPECT_TRUE(scene.wanted({subject,false},0).empty());
    EXPECT_TRUE(std::ranges::find(picked,1)!=picked.end());
}
TEST(Crowd, SearchingDescribesEveryoneTwiceWithoutStarvingAnyone) {
    Scene scene;
    std::vector<Detection> row;
    for (int i=0; i<6; ++i) row.push_back(person(0.08+i*0.16,i));
    scene.step(row);
    std::map<int,int> looks;
    for (int cycle=0; cycle<6; ++cycle) {
        const auto picked = scene.describe({-1,true});
        EXPECT_EQ(picked.size(),2u);
        for (int i : picked) ++looks[scene.people[size_t(i)].track];
        scene.step(row);
    }
    ASSERT_EQ(looks.size(),6u);
    for (const auto& [id,count] : looks) EXPECT_EQ(count,2) << id;
}
TEST(Crowd, SearchingRepeatsLooksAboutEvery300Milliseconds) {
    Scene scene;
    scene.step({person(0.3)});
    int looks = 0;
    for (int i=0; i<24; ++i) {
        looks += int(scene.describe({-1,true}).size());
        scene.step({person(0.3)});
    }
    EXPECT_GE(looks,7);
    EXPECT_LE(looks,12);
}
TEST(Crowd, WantedChangesOnlyAfterLearning) {
    Scene scene;
    scene.step({person(0.2),person(0.5),person(0.8)});
    const auto first = scene.wanted({});
    EXPECT_EQ(first.size(),2u);
    EXPECT_EQ(scene.wanted({}),first);
    for (int i : first) scene.learn(i);
    const auto next = scene.wanted({});
    ASSERT_EQ(next.size(),1u);
    EXPECT_TRUE(std::ranges::find(first,next[0])==first.end());
}
TEST(Crowd, PeopleTooSmallToDescribeDoNotBlockTheRest) {
    Scene scene;
    const std::vector<Detection> row{person(0.1),person(0.3),person(0.5),person(0.7)};
    scene.step(row);
    const int subject = scene.people[3].track;
    int subjectLooks = 0;
    for (int i=0; i<40; ++i) {
        for (int picked : scene.wanted({subject,i>=20})) {
            scene.crowd.learn(scene.people[size_t(picked)],picked==3 ? someLook() : nullptr,scene.now);
            subjectLooks += picked==3;
        }
        scene.step(row);
    }
    EXPECT_GE(subjectLooks,6);
    EXPECT_EQ(scene.people[0].lookCount,0);
}
TEST(Crowd, CalmSceneCostsAboutOneLookASecond) {
    Scene scene;
    const std::vector<Detection> row{person(0.15),person(0.4),person(0.65),person(0.9)};
    scene.step(row);
    const int subject = scene.people[1].track;
    for (int i=0; i<4; ++i) { scene.describe({subject,false}); scene.step(row); }
    int looks = 0;
    for (int i=0; i<80; ++i) {
        for (int picked : scene.describe({subject,false})) { EXPECT_EQ(picked,1); ++looks; }
        scene.step(row);
    }
    EXPECT_GE(looks,8);
    EXPECT_LE(looks,11);
    EXPECT_TRUE(scene.wanted({-1,false}).empty());
}
TEST(Crowd, FollowsTwentyFourPeople) {
    Scene scene;
    const auto row = [](int cycle) {
        std::vector<Detection> people;
        for (int i=0; i<cst::MaxPeople; ++i) {
            const double sway = 0.01*std::sin(cycle*0.3+i);
            people.push_back({QRectF(0.02+(i%12)*0.08+sway,i<12 ? 0.1 : 0.55,0.05,0.22),0.8f,clothes(i%4)});
        }
        return people;
    };
    scene.step(row(0));
    std::vector<int> ids;
    for (const auto& p : scene.people) ids.push_back(p.track);
    EXPECT_EQ(std::set<int>(ids.begin(),ids.end()).size(),size_t(cst::MaxPeople));
    for (int cycle=1; cycle<=100; ++cycle) {
        scene.describe({ids[5],cycle>50});
        scene.step(row(cycle));
        for (size_t i=0; i<ids.size(); ++i) ASSERT_EQ(scene.people[i].track,ids[i]);
        ASSERT_FALSE(scene.anyDoubt());
        // Two looks a cycle reach all 24 people in 12 cycles.
        if (cycle==12) for (const auto& p : scene.people) EXPECT_EQ(p.lookCount,1);
    }
    for (const auto& p : scene.people) EXPECT_GE(p.lookCount,5);
}
TEST(Crowd, SurvivesClockJumpsAndLongGaps) {
    Scene scene;
    scene.hold({person(0.3),person(0.7)},8);
    const int id = scene.people[0].track;
    scene.learnAll();
    scene.at(-10s,{person(0.3),person(0.7)});
    EXPECT_EQ(scene.people[0].track,id);
    EXPECT_FALSE(scene.anyDoubt());
    for (int i=0; i<9; ++i) scene.step({person(0.3),person(0.7)});
    EXPECT_EQ(scene.wanted({id,false}),std::vector{0});
    scene.at(0s,{person(0.3),person(0.7)});
    EXPECT_EQ(scene.people[0].track,id);
    scene.at(1h,{person(0.3),person(0.7)});
    EXPECT_GT(scene.people[0].track,id);
    EXPECT_FALSE(scene.anyDoubt());
    scene.hold({},20);
    EXPECT_TRUE(scene.wanted({id,true}).empty());
}
// People wander, stop, turn back, pass each other and get missed, with the detector's own duplicate removal.
TEST(Crowd, WanderingPeopleRarelySwitchSilentlyInAnHour) {
    struct Actor { double x, speed, height; int missed; };
    int silent = 0, hiddenSamples = 0;
    for (unsigned seed=1; seed<=60; ++seed) {
        Scene scene(seed);
        auto& random = scene.random;
        const auto uniform = [&](double low, double high) { return std::uniform_real_distribution<double>(low,high)(random); };
        std::vector<Actor> actors;
        const int count = 2+int(seed%3);
        for (int i=0; i<count; ++i) actors.push_back({0.15+i*0.7/(count-1),0,uniform(0.40,0.50),0});
        std::map<int,int> learned; // Track to the person its last look showed.
        std::map<int,bool> wrong;
        std::map<int,int> lastSeen;
        std::map<int,int> excusedUntil;
        for (int cycle=0; cycle<480; ++cycle) {
            std::vector<Detection> next;
            std::vector<int> actorOf;
            for (int i=0; i<count; ++i) {
                auto& a = actors[size_t(i)];
                if (uniform(0,1)<0.06) a.speed = uniform(0,1)<0.3 ? 0 : uniform(-0.028,0.028);
                if (a.x<0.08) a.speed = std::abs(a.speed);
                if (a.x>0.92) a.speed = -std::abs(a.speed);
                a.x += a.speed;
                if (a.missed>0) --a.missed;
                else if (uniform(0,1)<0.02) a.missed = int(uniform(1,5));
                if (a.missed>0) continue;
                const double width = a.height*0.23*(uniform(0,1)<0.05 ? 1.6 : 1);
                const QRectF box(a.x-width/2,0.75-a.height,width,a.height);
                // Nearer people come first in the list and hide those behind them.
                const bool hidden = std::ranges::any_of(next,[&](const auto& other) {
                    const auto both = box.intersected(other.box);
                    const double shared = both.width()*both.height(), own = width*a.height,
                        theirs = other.box.width()*other.box.height();
                    return shared/(own+theirs-shared)>0.42 || shared/std::min(own,theirs)>0.70;
                });
                if (hidden) { ++hiddenSamples; continue; }
                next.push_back({box,uniform(0,1)<0.05 ? 0.35f : 0.85f,clothes(seed%2 ? 3 : i*16)});
                actorOf.push_back(i);
                // Nothing in the boxes can reveal someone who was hidden for longer than tracks are kept.
                if (cycle-lastSeen[i]>15) excusedUntil[i] = cycle+40;
                lastSeen[i] = cycle;
            }
            scene.step(next);
            for (size_t i=0; i<scene.people.size(); ++i) {
                const auto& p = scene.people[i];
                if (p.track<0 || !p.lookCount) continue;
                const bool bad = !p.doubtful && learned[p.track]!=actorOf[i];
                if (bad && !wrong[p.track] && cycle>=excusedUntil[actorOf[i]] &&
                    cycle>=excusedUntil[learned[p.track]])
                    ++silent;
                wrong[p.track] = bad;
            }
            for (int i : scene.describe({1,cycle%160>120}))
                learned[scene.people[size_t(i)].track] = actorOf[size_t(i)];
        }
    }
    EXPECT_GT(hiddenSamples,5000);
    // A person missed by the detector at the same moment another appears in their place cannot be told apart.
    EXPECT_LE(silent,3);
}
TEST(Crowd, LoneWandererKeepsOneIdForAnHour) {
    int doubts = 0, ids = 0;
    for (unsigned seed=1; seed<=60; ++seed) {
        Scene scene(seed);
        const auto uniform = [&](double low, double high) { return std::uniform_real_distribution<double>(low,high)(scene.random); };
        double x = 0.5, speed = 0;
        int missed = 0, last = -1, gesture = 0;
        for (int cycle=0; cycle<480; ++cycle) {
            if (uniform(0,1)<0.06) speed = uniform(0,1)<0.3 ? 0 : uniform(-0.028,0.028);
            if (x<0.08) speed = std::abs(speed);
            if (x>0.92) speed = -std::abs(speed);
            x += speed;
            if (missed>0) --missed;
            else if (uniform(0,1)<0.04) missed = int(uniform(1,6));
            if (gesture>0) --gesture;
            else if (uniform(0,1)<0.03) gesture = int(uniform(1,8));
            if (missed>0) { scene.step({}); continue; }
            auto p = person(x,speed<0 ? 3 : 48,uniform(0,1)<0.08 ? 0.35f : 0.9f);
            if (gesture>0) p.box.setWidth(Width*2);
            scene.step({p});
            const auto& seen = scene.people[0];
            if (seen.track<0) continue;
            if (seen.doubtful) { ++doubts; scene.learn(0); }
            if (last>=0 && seen.track!=last) ++ids;
            last = seen.track;
        }
    }
    // Only a full-speed turn that is missed for over half a second may cost an extra look.
    EXPECT_LE(doubts,3);
    EXPECT_EQ(ids,0);
}
}
