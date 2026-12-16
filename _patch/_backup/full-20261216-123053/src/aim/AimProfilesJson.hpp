#pragma once
#include "src/aim/AimProfiles.hpp"
#include "third_party/json.hpp"
#include <cmath>
#include <type_traits>
#include <stdexcept>
namespace aim_profiles {
    template<class Visitor> void Visit(AimSettings& aim,TriggerSettings& trigger,SoundSettings& sound,Visitor visit) {
        visit("aim.enabled",aim.enabled);
        visit("aim.key",aim.key);
        visit("aim.mode",aim.mode);
        visit("aim.hitboxes",aim.hitboxes);
        visit("aim.hitboxPriority",aim.hitboxPriority);
        visit("aim.targetSwitchMargin",aim.targetSwitchMargin);
        visit("aim.showFovCircle",aim.showFovCircle);
        visit("aim.humanisation",aim.humanisation);
        visit("aim.recoilX",aim.recoilX);
        visit("aim.recoilY",aim.recoilY);
        visit("aim.smoothness",aim.smoothness);
        visit("aim.fov",aim.fov);
        visit("aim.reactionDelay",aim.reactionDelay);
        visit("aim.players",aim.players);
        visit("aim.enemiesOnly",aim.enemiesOnly);
        visit("aim.team",aim.team);
        visit("aim.targetLock",aim.targetLock);
        visit("aim.recoilControl",aim.recoilControl);
        visit("aim.recoilVisual",aim.recoilVisual);
        visit("aim.overshoot",aim.overshoot);
        visit("aim.whiff",aim.whiff);
        visit("aim.leadScale",aim.leadScale);
        visit("aim.latency",aim.latency);
        visit("aim.tremor",aim.tremor);
        visit("aim.settle",aim.settle);
        visit("aim.deadzone",aim.deadzone);
        visit("aim.pitchLooseness",aim.pitchLooseness);
        visit("aim.maxTurnSpeed",aim.maxTurnSpeed);
        visit("aim.reactionJitter",aim.reactionJitter);
        visit("trigger.enabled",trigger.enabled);
        visit("trigger.key",trigger.key);
        visit("trigger.mode",trigger.mode);
        visit("trigger.headOnly",trigger.headOnly);
        visit("trigger.delay",trigger.delay);
        visit("trigger.hitchance",trigger.hitchance);
        visit("trigger.humanised",trigger.humanised);
        visit("trigger.humanReaction",trigger.humanReaction);
        visit("trigger.humanWhiff",trigger.humanWhiff);
        visit("trigger.wallbang",trigger.wallbang);
        visit("trigger.wallThickness",trigger.wallThickness);
        visit("sound.enabled",sound.enabled);
        visit("sound.enemies",sound.enemies);
        visit("sound.friendly",sound.friendly);
        visit("sound.teammatesEnemies",sound.teammatesEnemies);
        visit("sound.dimOccluded",sound.dimOccluded);
        visit("sound.maxDistance",sound.maxDistance);
        visit("sound.enemy.r",sound.enemyColour.x);
        visit("sound.enemy.g",sound.enemyColour.y);
        visit("sound.enemy.b",sound.enemyColour.z);
        visit("sound.enemy.a",sound.enemyColour.w);
        visit("sound.friendly.r",sound.friendlyColour.x);
        visit("sound.friendly.g",sound.friendlyColour.y);
        visit("sound.friendly.b",sound.friendlyColour.z);
        visit("sound.friendly.a",sound.friendlyColour.w);
        visit("colour.recoilVisual.r",aim.recoilVisualColour.x);
        visit("colour.recoilVisual.g",aim.recoilVisualColour.y);
        visit("colour.recoilVisual.b",aim.recoilVisualColour.z);
        visit("colour.recoilVisual.a",aim.recoilVisualColour.w);
    }
    inline nlohmann::json Capture(Profile profile) {
        auto values=nlohmann::json::object();
        Visit(profile.aim,profile.trigger,profile.sound,[&](const std::string& key,const auto& value){values[key]=value;});
        return values;
    }
    inline Profile Read(const nlohmann::json& values) {
        Profile profile;
        Visit(profile.aim,profile.trigger,profile.sound,[&](const std::string& key,auto& value){
            using T=std::decay_t<decltype(value)>;
            // New controls are optional in older Global and category profiles.
                        // Missing keys keep the default. Older profiles load cleanly and
            // newer ones can be read by older builds without throwing.
            if(!values.contains(key))return;
            const auto& v=values.at(key);
            if constexpr(std::is_same_v<T,bool>) {
                if(!v.is_boolean())throw std::runtime_error("Expected aim toggle");
            } else {
                if(!v.is_number() || !std::isfinite(v.get<double>()))throw std::runtime_error("Expected finite aim value");
                double low=0,high=1;
                if(key=="aim.key" || key=="trigger.key"){low=ImGuiKey_NamedKey_BEGIN;high=ImGuiKey_MouseX2;}
                else if(key=="aim.hitboxes"){low=1;high=31;}
                else if(key=="aim.hitboxPriority"){low=0;high=2;}
                else if(key=="aim.targetSwitchMargin"){low=0;high=5;}
                else if(key=="aim.smoothness"){low=1;high=10;}
                else if(key=="aim.fov"){low=1;high=180;}
                else if(key=="aim.reactionDelay" || key=="trigger.delay")high=500;
                else if(key=="aim.overshoot" || key=="aim.pitchLooseness")high=60;
                else if(key=="aim.leadScale")high=150;
                else if(key=="aim.latency")high=200;
                else if(key=="aim.tremor")high=1.5;
                else if(key=="aim.maxTurnSpeed"){low=100;high=2000;}
                else if(key=="aim.deadzone"){low=2;high=100;}
                else if(key=="trigger.humanReaction"){low=40;high=400;}
                else if(key=="trigger.humanWhiff")high=60;
                else if(key=="trigger.wallThickness"){low=4;high=80;}
                else if(key=="sound.maxDistance"){low=200;high=4000;}
                else if(key=="aim.humanisation" || key=="aim.recoilX" || key=="aim.recoilY" || key=="aim.settle" || key=="aim.reactionJitter" || key=="aim.whiff" || key=="trigger.hitchance")high=100;
                const double n=v.get<double>();
                if(n<low || n>high || (!std::is_floating_point_v<T> && n!=std::floor(n)))throw std::runtime_error("Aim value outside supported range");
            }
            value=v.get<T>();
        });
        return profile;
    }
    inline nlohmann::json CaptureCategories(const Store& store) {
        auto j=nlohmann::json::object();
        for(int i=0;i<6;++i)j[Keys[i]]={{"enabled",store.categories[i].enabled},{"initialized",store.categories[i].initialized},{"settings",Capture(store.categories[i].settings)}};
        return j;
    }
    inline std::array<Override,6> ReadCategories(const nlohmann::json& j) {
        if(!j.is_object())throw std::runtime_error("Invalid aim categories");
        std::array<Override,6> result{};
        for(int i=0;i<6;++i) {
            if(!j.contains(Keys[i]))continue;
            const auto& entry=j.at(Keys[i]);
            if(!entry.at("enabled").is_boolean())throw std::runtime_error("Invalid aim override toggle");
            result[i].enabled=entry.at("enabled").get<bool>();
            if(entry.contains("initialized") && !entry.at("initialized").is_boolean())throw std::runtime_error("Invalid aim override state");
            result[i].initialized=result[i].enabled || entry.value("initialized",true);
            result[i].settings=Read(entry.at("settings"));
        }
        return result;
    }
}
