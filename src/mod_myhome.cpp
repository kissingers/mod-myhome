#include "ScriptMgr.h"
#include "Player.h"
#include "GameObject.h"
#include "Creature.h"
#include "Pet.h"
#include "WorldSession.h"
#include "Map.h"
#include "GridDefines.h"
#include "Chat.h"
#include "Config.h"
#include "DatabaseEnv.h"
#include "DBCStructure.h"
#include "DBCStores.h"
#include "GossipDef.h"
#include "ScriptedCreature.h"
#include "ScriptedGossip.h"
#include "ObjectAccessor.h"
#include <unordered_map>
#include <vector>

#define HOME_MAP_ID 1 // 替换为实际的地图ID
#define HOME_ZONE_ID 876 // 替换为实际的家园区域ID
#define CHICKEN_CREATURE_ENTRY 100001 // 小鸡生物ID
#define FARM_PLOT_TEMPLATE_START 100002 // 农田地块起始ID
#define FARM_PLOT_TEMPLATE_END 100011   // 农田地块结束ID (共10个地块)
#define CROP_STAGE_1_GO_ENTRY 100101 // 刚种植阶段的GO Entry
#define CROP_STAGE_2_GO_ENTRY 100102 // 浇水过阶段的GO Entry
#define CROP_STAGE_3_GO_ENTRY 100103 // 成熟阶段的GO Entry
#define CROP_STAGE_4_GO_ENTRY 100104 // 枯萎阶段的GO Entry
#define ITEM_HERB 12345 // 草药物品ID

struct FarmPlotData
{
    uint32 playerGuid;
    uint32 plotId; // 农田地块的GUID
    time_t plantedTime;
    uint32 growthStage; // 1=刚种植, 2=浇水过的, 3=成熟的, 4=枯萎的
    uint32 cropGoGuid; // 动态生成的作物GO GUID
};

class MyHomeSystem
{
public:
    static MyHomeSystem* instance()
    {
        static MyHomeSystem instance;
        return &instance;
    }

    uint32 GetPlayerHomePhaseId(uint32 accountId)
    {
        return accountId; // 直接使用账户ID作为相位ID
    }
    
    // 检查玩家是否在家园地图
    bool IsInPlayerHomeArea(uint32 zoneId)
    {
        return zoneId == HOME_ZONE_ID;
    }

    void LoadFarmPlotData(uint32 playerGuid)
    {
        if (farmPlots.find(playerGuid) != farmPlots.end())
            return;

        // 使用Query方法替代PQuery
        std::string query = "SELECT plot_id, planted_time, growth_stage, crop_go_guid FROM mod_myhome_farm_plots WHERE player_guid = " + std::to_string(playerGuid);
        QueryResult result = CharacterDatabase.Query(query);

        if (result)
        {
            do
            {
                Field* fields = result->Fetch();
                FarmPlotData data;
                data.playerGuid = playerGuid;
                data.plotId = fields[0].Get<uint32>(); // 使用Get<uint32>()替代GetUInt32()
                data.plantedTime = fields[1].Get<uint64>();
                data.growthStage = fields[2].Get<uint32>();
                data.cropGoGuid = fields[3].Get<uint32>();

                farmPlots[playerGuid][data.plotId] = data;
            } while (result->NextRow());
        }
    }

    void SaveFarmPlotData(uint32 playerGuid, uint32 plotId)
    {
        auto it = farmPlots.find(playerGuid);
        if (it == farmPlots.end()) return;
        
        auto plotIt = it->second.find(plotId);
        if (plotIt == it->second.end()) return;
        
        FarmPlotData& data = plotIt->second;
        
        // 使用直接SQL语句替代预处理语句
        std::string insert_query = "REPLACE INTO mod_myhome_farm_plots (player_guid, plot_id, planted_time, growth_stage, crop_go_guid) VALUES (" +
                                   std::to_string(data.playerGuid) + ", " +
                                   std::to_string(data.plotId) + ", " +
                                   std::to_string((uint64)data.plantedTime) + ", " +
                                   std::to_string(data.growthStage) + ", " +
                                   std::to_string(data.cropGoGuid) + ")";
        CharacterDatabase.Execute(insert_query);
    }

    void DeleteFarmPlotData(uint32 playerGuid, uint32 plotId)
    {
        // 使用直接SQL语句替代预处理语句
        std::string delete_query = "DELETE FROM mod_myhome_farm_plots WHERE player_guid = " + std::to_string(playerGuid) + 
                                   " AND plot_id = " + std::to_string(plotId);
        CharacterDatabase.Execute(delete_query);
        
        auto it = farmPlots.find(playerGuid);
        if (it != farmPlots.end())
            it->second.erase(plotId);
    }

    std::unordered_map<uint32, std::unordered_map<uint32, FarmPlotData>> farmPlots;
    std::unordered_map<uint32, Creature*> activeChickens; // playerGuid -> chicken creature
};

#define sMyHome MyHomeSystem::instance()

class MyHomeGlobalScript : public GlobalScript
{
public:
    MyHomeGlobalScript() : GlobalScript("MyHomeGlobalScript") {}

    void OnBeforeWorldObjectSetPhaseMask(WorldObject const* worldObject, uint32 & /*oldPhaseMask*/, uint32 & /*newPhaseMask*/, bool &useCombinedPhases, bool & /*update*/)
    {
        if (worldObject->GetZoneId() == HOME_ZONE_ID)
            useCombinedPhases = false;  // 禁用组合相位，允许独立相位
    }
};

class MyHomePlayerScript : public PlayerScript
{
public:
    MyHomePlayerScript() : PlayerScript("MyHomePlayerScript") {}

    void OnPlayerUpdateZone(Player* player, uint32 newZone, uint32 /*newArea*/)
    {
        if (!player)
            return;

        // 检查玩家是否进入家园区域
        if (sMyHome->IsInPlayerHomeArea(newZone))
        {
            HandlePlayerEnterHome(player);
        }
        else
        {
            // 检查玩家是否离开家园区域
            if (sMyHome->IsInPlayerHomeArea(player->GetZoneId()))
            {
                HandlePlayerLeaveHome(player);
            }
        }
    }

    void OnPlayerLogin(Player* player)
    {
        if (!player)
            return;

        // 如果玩家登录时就在家园区域，则立即应用家园逻辑
        if (sMyHome->IsInPlayerHomeArea(player->GetZoneId()))
        {
            HandlePlayerEnterHome(player);
        }
    }

private:
    void HandlePlayerEnterHome(Player* player)
    {
        if (!player)
            return;

        // 直接使用账户ID设置相位
        uint32 phaseId = sMyHome->GetPlayerHomePhaseId(player->GetSession()->GetAccountId());
        uint32 phaseMask = 1 << phaseId;
        player->SetPhaseMask(phaseMask, true);

        // 加载农场数据
        sMyHome->LoadFarmPlotData(player->GetGUID().GetCounter());

        // 重生已存在的作物
        RespawnCropsForPlayer(player);

        // 生成小鸡宠物
        SpawnChickenPet(player);
    }

    void HandlePlayerLeaveHome(Player* player)
    {
        if (!player)
            return;

        // 移除小鸡宠物
        RemoveChickenPet(player);
    }

    void RespawnCropsForPlayer(Player* player)
    {
        if (!player || !player->GetMap())
            return;

        uint32 playerGuid = player->GetGUID().GetCounter();
        auto playerPlots = sMyHome->farmPlots.find(playerGuid);
        if (playerPlots == sMyHome->farmPlots.end())
            return;

        for (auto& plotPair : playerPlots->second)
        {
            FarmPlotData& data = plotPair.second;
            
            // 遍历地图上的所有GameObject来找匹配的地块
            GameObject* plotGo = nullptr;
            for (auto const& pair : player->GetMap()->GetGameObjectBySpawnIdStore())
            {
                if (pair.second && pair.second->GetGUID().GetCounter() == data.plotId)
                {
                    plotGo = pair.second;
                    break;
                }
            }
            
            if (plotGo)
            {
                // 根据生长阶段创建作物
                uint32 cropEntry = 0;
                switch(data.growthStage)
                {
                    case 1: cropEntry = CROP_STAGE_1_GO_ENTRY; break;
                    case 2: cropEntry = CROP_STAGE_2_GO_ENTRY; break;
                    case 3: cropEntry = CROP_STAGE_3_GO_ENTRY; break;
                    case 4: cropEntry = CROP_STAGE_4_GO_ENTRY; break;
                    default: continue;
                }

                float x, y, z, o;
                plotGo->GetPosition(x, y, z, o);
                
                // 创建作物GameObject（设置为不可交互）
                GameObject* cropGo = player->SummonGameObject(cropEntry, x, y, z + 0.5f, o, 0, 0, 0, 0, 0);
                if (cropGo)
                {
                    // 设置为非交互状态（通过移除互动标志）
                    cropGo->SetFlag(GAMEOBJECT_FLAGS, GO_FLAG_NOT_SELECTABLE);
                    
                    data.cropGoGuid = cropGo->GetGUID().GetCounter();
                    sMyHome->SaveFarmPlotData(playerGuid, data.plotId);
                }
            }
        }
    }

    void SpawnChickenPet(Player* player)
    {
        if (!player || !sMyHome->IsInPlayerHomeArea(player->GetZoneId()))
            return;

        uint32 playerGuid = player->GetGUID().GetCounter();
        
        // 移除现有的小鸡宠物
        RemoveChickenPet(player);

        // 创建小鸡宠物
        Creature* chicken = player->SummonCreature(CHICKEN_CREATURE_ENTRY,
                                                  player->GetPositionX() + 2.0f,
                                                  player->GetPositionY(),
                                                  player->GetPositionZ(),
                                                  player->GetOrientation(),
                                                  TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT,
                                                  7200000); // 2小时后消失

        if (chicken)
        {
            // 设置为跟随玩家
            chicken->GetMotionMaster()->MoveFollow(player, PET_FOLLOW_DIST, player->GetFollowAngle());
            sMyHome->activeChickens[playerGuid] = chicken;
        }
    }

    void RemoveChickenPet(Player* player)
    {
        if (!player)
            return;

        uint32 playerGuid = player->GetGUID().GetCounter();
        auto it = sMyHome->activeChickens.find(playerGuid);
        if (it != sMyHome->activeChickens.end())
        {
            if (Creature* chicken = it->second)
            {
                if (chicken->IsAlive())
                    chicken->DespawnOrUnsummon();
            }
            sMyHome->activeChickens.erase(it);
        }
    }
};

class MyHomeFarmingScript : public GameObjectScript
{
public:
    MyHomeFarmingScript() : GameObjectScript("MyHomeFarmingScript") {}

    bool OnGossipHello(Player* player, GameObject* go)
    {
        if (!player || !go || !sMyHome->IsInPlayerHomeArea(player->GetZoneId()))
            return false;

        // 检查是否为农田地块
        if (IsFarmPlot(go))
        {
            uint32 playerGuid = player->GetGUID().GetCounter();
            uint32 plotId = go->GetGUID().GetCounter();
            
            auto playerPlots = sMyHome->farmPlots.find(playerGuid);
            if (playerPlots != sMyHome->farmPlots.end() && 
                playerPlots->second.find(plotId) != playerPlots->second.end())
            {
                // 已有作物，根据状态显示不同选项
                FarmPlotData& data = playerPlots->second[plotId];
                if (data.growthStage == 3) // 成熟
                {
                    AddGossipItemFor(player, GOSSIP_ICON_CHAT, "收获作物", GOSSIP_SENDER_MAIN, 2000 + plotId);
                }
                else if (data.growthStage == 1 || data.growthStage == 2) // 刚种植或浇水过
                {
                    AddGossipItemFor(player, GOSSIP_ICON_CHAT, "浇水作物", GOSSIP_SENDER_MAIN, 1002 + plotId);
                }
                else if (data.growthStage == 4) // 枯萎
                {
                    AddGossipItemFor(player, GOSSIP_ICON_CHAT, "铲除枯萎作物", GOSSIP_SENDER_MAIN, 3000 + plotId);
                }
            }
            else
            {
                // 无作物，显示种植选项
                AddGossipItemFor(player, GOSSIP_ICON_CHAT, "在此种植作物", GOSSIP_SENDER_MAIN, 1001);
            }
            
            AddGossipItemFor(player, GOSSIP_ICON_CHAT, "取消", GOSSIP_SENDER_MAIN, 9999);
            SendGossipMenuFor(player, 1, go->GetGUID());
            return true;
        }

        return false;
    }

    bool OnGossipSelect(Player* player, GameObject* go, uint32 /*sender*/, uint32 action)
    {
        ClearGossipMenuFor(player);
        
        uint32 plotId = go->GetGUID().GetCounter();
        
        if (action == 1001) // 种植作物
        {
            PlantCrop(player, go, plotId);
        }
        else if (action >= 1002 && action < 2000) // 浇水作物
        {
            WaterCrop(player, go, action - 1002);
        }
        else if (action >= 2000 && action < 3000) // 收获作物
        {
            HarvestCrop(player, go, action - 2000);
        }
        else if (action >= 3000 && action < 4000) // 铲除枯萎作物
        {
            ClearWitheredCrop(player, go, action - 3000);
        }
        else if (action == 9999) // 取消
        {
            // 直接关闭菜单
        }

        CloseGossipMenuFor(player);
        return true;
    }

    // 直接点击交互函数
    bool OnGameObjectUse(Player* player, GameObject* go)
    {
        if (!player || !go || !sMyHome->IsInPlayerHomeArea(player->GetZoneId()))
            return false;

        // 检查是否为农田地块
        if (IsFarmPlot(go))
        {
            uint32 playerGuid = player->GetGUID().GetCounter();
            uint32 plotId = go->GetGUID().GetCounter();
            
            auto playerPlots = sMyHome->farmPlots.find(playerGuid);
            if (playerPlots != sMyHome->farmPlots.end() && 
                playerPlots->second.find(plotId) != playerPlots->second.end())
            {
                // 已有作物，根据状态执行操作
                FarmPlotData& data = playerPlots->second[plotId];
                if (data.growthStage == 3) // 成熟 - 收获
                {
                    HarvestCrop(player, go, plotId);
                    return true;
                }
                else if (data.growthStage == 1 || data.growthStage == 2) // 刚种植或浇水过 - 浇水
                {
                    WaterCrop(player, go, plotId);
                    return true;
                }
                else if (data.growthStage == 4) // 枯萎 - 铲除
                {
                    ClearWitheredCrop(player, go, plotId);
                    return true;
                }
            }
            else
            {
                // 无作物 - 种植
                PlantCrop(player, go, plotId);
                return true;
            }
        }
        
        return false;
    }

private:
    bool IsFarmPlot(GameObject* go)
    {
        if (!go) return false;
        uint32 entry = go->GetEntry();
        return entry >= FARM_PLOT_TEMPLATE_START && entry <= FARM_PLOT_TEMPLATE_END;
    }

    void PlantCrop(Player* player, GameObject* plotGo, uint32 plotId)
    {
        if (!player || !plotGo)
            return;

        uint32 playerGuid = player->GetGUID().GetCounter();

        // 检查玩家是否已有该地块的作物
        auto playerPlots = sMyHome->farmPlots.find(playerGuid);
        if (playerPlots != sMyHome->farmPlots.end())
        {
            if (playerPlots->second.find(plotId) != playerPlots->second.end())
            {
                ChatHandler(player->GetSession()).PSendSysMessage("这个地块已经有作物了！");
                return;
            }
        }

        // 获取农田地块的位置
        float x, y, z, o;
        plotGo->GetPosition(x, y, z, o);
        
        // 创建作物GameObject（刚种植阶段，设置为不可交互）
        GameObject* cropGo = player->SummonGameObject(CROP_STAGE_1_GO_ENTRY, x, y, z + 0.5f, o, 0, 0, 0, 0, 0);
        if (cropGo)
        {
            // 设置为非交互状态
            cropGo->SetFlag(GAMEOBJECT_FLAGS, GO_FLAG_NOT_SELECTABLE);
            
            // 添加到农场数据
            FarmPlotData data;
            data.playerGuid = playerGuid;
            data.plotId = plotId;
            data.plantedTime = time(nullptr);
            data.growthStage = 1; // 初始为刚种植状态
            data.cropGoGuid = cropGo->GetGUID().GetCounter();

            sMyHome->farmPlots[playerGuid][plotId] = data;
            sMyHome->SaveFarmPlotData(playerGuid, plotId);

            ChatHandler(player->GetSession()).PSendSysMessage("作物已种植！现在需要浇水来促进生长。");
        }
    }

    void WaterCrop(Player* player, GameObject* plotGo, uint32 plotId)
    {
        if (!player || !plotGo)
            return;

        uint32 playerGuid = player->GetGUID().GetCounter();
        
        auto playerPlots = sMyHome->farmPlots.find(playerGuid);
        if (playerPlots == sMyHome->farmPlots.end())
        {
            ChatHandler(player->GetSession()).PSendSysMessage("没有找到作物数据！");
            return;
        }

        auto plotIt = playerPlots->second.find(plotId);
        if (plotIt == playerPlots->second.end())
        {
            ChatHandler(player->GetSession()).PSendSysMessage("没有找到对应的作物！");
            return;
        }

        FarmPlotData& data = plotIt->second;
        
        if (data.growthStage != 1 && data.growthStage != 2) // 必须是刚种植或已浇水状态才能再次浇水
        {
            ChatHandler(player->GetSession()).PSendSysMessage("作物状态不对，无法浇水！");
            return;
        }

        // 遍历地图上的所有GameObject来找匹配的作物
        GameObject* currentCropGo = nullptr;
        for (auto const& pair : player->GetMap()->GetGameObjectBySpawnIdStore())
        {
            if (pair.second && pair.second->GetGUID().GetCounter() == data.cropGoGuid)
            {
                currentCropGo = pair.second;
                break;
            }
        }
        
        if (currentCropGo)
        {
            currentCropGo->SetRespawnTime(0);
            currentCropGo->Delete();
        }

        // 获取农田地块的位置
        float x, y, z, o;
        plotGo->GetPosition(x, y, z, o);
        
        // 创建新的浇水后作物GO（设置为不可交互）
        GameObject* newCropGo = player->SummonGameObject(CROP_STAGE_2_GO_ENTRY, x, y, z + 0.5f, o, 0, 0, 0, 0, 0);
        if (newCropGo)
        {
            newCropGo->SetFlag(GAMEOBJECT_FLAGS, GO_FLAG_NOT_SELECTABLE);
            
            // 更新作物状态为已浇水
            data.growthStage = 2;
            data.cropGoGuid = newCropGo->GetGUID().GetCounter();
            sMyHome->SaveFarmPlotData(playerGuid, plotId);

            ChatHandler(player->GetSession()).PSendSysMessage("作物已浇水！继续生长中...");
        }
    }

    void HarvestCrop(Player* player, GameObject* plotGo, uint32 plotId)
    {
        if (!player || !plotGo)
            return;

        uint32 playerGuid = player->GetGUID().GetCounter();
        
        auto playerPlots = sMyHome->farmPlots.find(playerGuid);
        if (playerPlots == sMyHome->farmPlots.end())
        {
            ChatHandler(player->GetSession()).PSendSysMessage("没有找到作物数据！");
            return;
        }

        auto plotIt = playerPlots->second.find(plotId);
        if (plotIt == playerPlots->second.end())
        {
            ChatHandler(player->GetSession()).PSendSysMessage("没有找到对应的作物！");
            return;
        }

        FarmPlotData& data = plotIt->second;
        
        if (data.growthStage != 3) // 必须是成熟状态才能收获
        {
            ChatHandler(player->GetSession()).PSendSysMessage("作物还未成熟或已枯萎！");
            return;
        }

        // 遍历地图上的所有GameObject来找匹配的作物
        GameObject* currentCropGo = nullptr;
        for (auto const& pair : player->GetMap()->GetGameObjectBySpawnIdStore())
        {
            if (pair.second && pair.second->GetGUID().GetCounter() == data.cropGoGuid)
            {
                currentCropGo = pair.second;
                break;
            }
        }
        
        if (currentCropGo)
        {
            currentCropGo->SetRespawnTime(0);
            currentCropGo->Delete();
        }

        // 给予奖励
        player->AddItem(ITEM_HERB, 2); // 奖励草药
        ChatHandler(player->GetSession()).PSendSysMessage("作物已收获！获得了2个草药。");

        // 直接从数据库和内存中删除记录（成熟作物收获后自动清理）
        sMyHome->DeleteFarmPlotData(playerGuid, plotId);
    }

    void ClearWitheredCrop(Player* player, GameObject* plotGo, uint32 plotId)
    {
        if (!player || !plotGo)
            return;

        uint32 playerGuid = player->GetGUID().GetCounter();
        
        auto playerPlots = sMyHome->farmPlots.find(playerGuid);
        if (playerPlots == sMyHome->farmPlots.end())
        {
            ChatHandler(player->GetSession()).PSendSysMessage("没有找到作物数据！");
            return;
        }

        auto plotIt = playerPlots->second.find(plotId);
        if (plotIt == playerPlots->second.end())
        {
            ChatHandler(player->GetSession()).PSendSysMessage("没有找到对应的作物！");
            return;
        }

        FarmPlotData& data = plotIt->second;
        
        if (data.growthStage != 4) // 必须是枯萎状态才能铲除
        {
            ChatHandler(player->GetSession()).PSendSysMessage("作物状态不对，无需铲除！");
            return;
        }

        // 遍历地图上的所有GameObject来找匹配的作物
        GameObject* currentCropGo = nullptr;
        for (auto const& pair : player->GetMap()->GetGameObjectBySpawnIdStore())
        {
            if (pair.second && pair.second->GetGUID().GetCounter() == data.cropGoGuid)
            {
                currentCropGo = pair.second;
                break;
            }
        }
        
        if (currentCropGo)
        {
            currentCropGo->SetRespawnTime(0);
            currentCropGo->Delete();
        }

        // 从数据库和内存中删除记录
        sMyHome->DeleteFarmPlotData(playerGuid, plotId);
        ChatHandler(player->GetSession()).PSendSysMessage("枯萎的作物已铲除，地块现在可以重新种植了！");
    }
};

class MyHomePetScript : public CreatureScript
{
public:
    MyHomePetScript() : CreatureScript("MyHomePetScript") {}

    CreatureAI* GetAI(Creature* creature) const
    {
        return new MyHomePetAI(creature);
    }

    struct MyHomePetAI : public ScriptedAI
    {
        MyHomePetAI(Creature* c) : ScriptedAI(c) {}

        void Reset()
        {
            me->SetReactState(REACT_PASSIVE);
        }

        void UpdateAI(uint32 /*diff*/)
        {
            // 简单的跟随逻辑
            if (me->HasUnitState(UNIT_STATE_FOLLOW))
                return;

            Player* owner = me->GetCharmerOrOwnerPlayerOrPlayerItself();
            if (owner && owner->GetDistance(me) > 10.0f)
            {
                me->GetMotionMaster()->MoveFollow(owner, PET_FOLLOW_DIST, owner->GetFollowAngle());
            }
        }
    };
};

class MyHomeWorldScript : public WorldScript
{
public:
    MyHomeWorldScript() : WorldScript("MyHomeWorldScript") {}

    void OnStartup()
    {
        // 创建数据库表
        CharacterDatabase.Execute(R"(
            CREATE TABLE IF NOT EXISTS `mod_myhome_farm_plots` (
              `player_guid` int(10) unsigned NOT NULL,
              `plot_id` int(10) unsigned NOT NULL,
              `planted_time` bigint(20) unsigned NOT NULL DEFAULT '0',
              `growth_stage` tinyint(3) unsigned NOT NULL DEFAULT '0',
              `crop_go_guid` int(10) unsigned NOT NULL DEFAULT '0',
              PRIMARY KEY (`player_guid`, `plot_id`)
            ) ENGINE=InnoDB DEFAULT CHARSET=utf8 COMMENT='MyHome Farm Plots';
        )");
    }
};

void AddModMyHomeScripts()
{
    new MyHomeGlobalScript();
    new MyHomePlayerScript();
    new MyHomeFarmingScript();
    new MyHomePetScript();
    new MyHomeWorldScript();
}