-- 实战测试的游戏内驱动，由 run.ps1 装进它建的测试模组，只用于 WSE2。
-- 跳过建角，落到大地图后遭遇敌人，进入战斗后执行 e2e_scenario.lua。
--
-- 全局表 E2E 供场景脚本使用：
--   E2E.frame            每帧调用的函数，场景脚本自己赋值
--   E2E.struck           被坐骑撞到的人的编号到撞击时刻的表，伤害为 0 也会记
--   E2E.formula(name)    请 run.ps1 换公式，换好后 E2E.formula_ready() 返回 true
--   E2E.finish(passed, failed)  写出结果行，run.ps1 看到后结束
local case = dofile("e2e_case.lua")
E2E = { case = case, struck = {} }

local file = assert(io.open("e2e.log", "w"))
function E2E.log(...)
    local words = { ... }
    for i = 1, select("#", ...) do words[i] = tostring(words[i]) end
    file:write(os.date("%H:%M:%S "), "E2E ", table.concat(words, " "), "\n")
    file:flush()
end
function E2E.logf(...) E2E.log(string.format(...)) end
function E2E.finish(passed, failed)
    E2E.frame = nil
    E2E.logf("RESULT %d passed, %d failed", passed, failed)
end

local requests = 0
function E2E.formula(name)
    requests = requests + 1
    E2E.logf("FORMULA %d %s", requests, name)
end
function E2E.formula_ready()
    local ack = io.open("e2e_formula.txt", "r")
    if not ack then return false end
    local number = ack:read("*n")
    ack:close()
    return number == requests
end

---------------------------------------------------------------- 位置与人马

E2E.time = os.clock

function E2E.ground(x, y)
    local p = game.pos.new()
    p.o.x, p.o.y, p.o.z = x, y, 100
    game.preg[118] = p
    game.position_set_z_to_ground_level(118)
    return game.preg[118].o.z
end

function E2E.pose(x, y, yaw)
    local p = game.pos.new()
    p:rotZ(yaw or 0)
    p.o.x, p.o.y, p.o.z = x, y, E2E.ground(x, y)
    return p
end

function E2E.position(agent)
    game.agent_get_position(120, agent)
    return game.preg[120].o
end

-- 前进速度，m/s
function E2E.speed(agent)
    game.agent_get_speed(120, agent)
    return game.preg[120].o.y
end

function E2E.place(agent, x, y, yaw)
    local p = E2E.pose(x, y, yaw)
    local horse = game.agent_get_horse(0, agent)
    if horse >= 0 then game.agent_set_position(horse, p) end
    game.agent_set_position(agent, p)
end

function E2E.send(agent, x, y)
    game.preg[119] = E2E.pose(x, y)
    game.agent_set_scripted_destination_no_attack(agent, 119, 1, 1)
end

-- 剩余生命的百分比
function E2E.health(agent) return (game.store_agent_hit_points(0, agent, 0)) end

-- 让 rider 换骑一匹新的马，返回马的编号。
function E2E.mount(rider, item)
    local old, at = game.agent_get_horse(0, rider), E2E.position(rider)
    game.preg[117] = E2E.pose(at.x, at.y)
    game.set_spawn_position(117)
    game.spawn_horse(item, 0)
    local horse = game.reg[0]
    game.agent_set_horse(rider, horse)
    if old >= 0 then game.agent_fade_out(old) end
    return horse
end

-- 南北长 length、东西宽 width 的一块最平的地，四周离地图边缘至少 margin，返回南端中点。
function E2E.field(width, length, margin)
    margin = margin or 15
    game.get_scene_boundaries(115, 116)
    local low, high = game.preg[115].o, game.preg[116].o
    local best, X, Y = math.huge
    for y = low.y + margin, high.y - length - margin, 8 do
        for x = low.x + margin + width / 2, high.x - margin - width / 2, 8 do
            local bottom, top = math.huge, -math.huge
            for dy = 0, length, 4 do
                for dx = -width / 2, width / 2, width / 2 do
                    local z = E2E.ground(x + dx, y + dy)
                    bottom, top = math.min(bottom, z), math.max(top, z)
                end
            end
            if top - bottom < best then best, X, Y = top - bottom, x, y end
        end
    end
    E2E.logf("field %.0f x %.0f at %.0f %.0f, uneven by %.2f m", width, length, X, Y, best)
    return X, Y
end

---------------------------------------------------------------- 从新游戏到战斗

local TEMPLATE = "mst_lead_charge"
local skipped, launched, started = false, false, false

-- 新游戏后的第一次菜单跳转是建角流程，直接改到大地图。
game.hookOperation("jump_to_menu", function(menu)
    if not skipped then
        skipped = true
        E2E.log("character creation skipped at menu", menu)
        game.change_screen_map()
        return false
    end
    return true
end)

local function meet_enemies()
    game.heal_party(0)
    game.troop_set_health(0, 100)
    for _, item in ipairs(case.outfit) do game.troop_add_item(0, item) end
    if #case.outfit > 0 then game.troop_equip_items(0) end
    for _, t in ipairs(case.own) do game.party_add_members(0, t[1], t[2]) end
    game.spawn_around_party(0, case.party_template)
    local party = game.reg[0]
    for _, t in ipairs(case.enemies) do game.party_add_members(party, t[1], t[2]) end
    game.start_encounter(party)
end

local function on_map()
    if launched or not skipped then return end
    launched = true
    E2E.log("map ready")
    local ok, why = pcall(meet_enemies)
    if not ok then E2E.log("ERROR", why) end
end

-- 1.1.1.8 没有 getNumTemplates，也不能拦截脚本，用大地图每帧都会调用的操作代替。
if pcall(function() return game.getNumTemplates() end) then
    game.hookScript(game.script.game_get_date_text, function()
        on_map()
        return true
    end)
else
    game.hookOperation(37, on_map)
end

-- 换到指定的场景，尽量平坦、少植被。遭遇和点「攻击」时各跳转一次，都要换。
-- 标志 0x500 是按地形参数生成、自动放出生点；原版的 0x200 会在进场时重新随机地形，去掉它，下面的参数才有效。
game.hookOperation("jump_to_scene", function()
    if not launched then return true end
    local ok, why = pcall(function()
        game.scene_set_flags(case.scene, 0x500)
        game.scene_set_terrain_seed(case.scene, case.seed)
        game.scene_set_river_seed(case.scene, case.seed)
        game.scene_set_flora_seed(case.scene, case.seed)
        game.scene_set_place_river(case.scene, 0)
        game.scene_set_disable_grass(case.scene, 1)
        game.scene_set_hill_height(case.scene, 0)
        game.scene_set_ruggedness(case.scene, 0)
        game.scene_set_vegetation(case.scene, case.vegetation or 0)
        game.scene_set_region_type(case.scene, case.region)
        game.scene_set_outer_terrain(case.scene, case.region == 5 and "outer_terrain_desert" or "outer_terrain_plain")
    end)
    E2E.log("scene", case.scene, "region", case.region, "seed", case.seed, ok and "set" or why)
    game.jump_to_scene(case.scene)
    return false
end)

-- 刷出来的马没有所属部队，原版脚本查它的士气会一直刷红字报错。
game.hookOperation("party_get_morale", function(...)
    local party = select(select("#", ...), ...)
    if party < 0 then return false, 50 end
    return true
end)

-- 战斗分出胜负后任务继续，直到场景脚本结束。
game.hookOperation("finish_mission", function() return not E2E.frame end)

---------------------------------------------------------------- 战斗中

local TI_BEFORE_MISSION_START, TI_ON_AGENT_HIT = -19, -28
game.addTrigger(TEMPLATE, TI_BEFORE_MISSION_START, 0, 0, function()
    game.scene_set_day_time(case.hour)
    return false
end)
game.addTrigger(TEMPLATE, TI_ON_AGENT_HIT, 0, 0, function()
    local agent = game.store_trigger_param_1(0)
    -- 0 号寄存器是武器，撞击时为 -1；骑手也可能先用武器砍中他
    if game.reg[0] < 0 then E2E.struck[agent] = E2E.time() end
    -- 玩家不受伤害，否则撤退结算框会挡住测试
    if E2E.frame and agent == E2E.player then game.set_trigger_result(0) end
    return false
end)

local entered
game.addTrigger(TEMPLATE, 0, 0, 0, function()
    local player = game.get_player_agent_no(0)
    if player < 0 then return false end
    entered = entered or E2E.time()
    if not started and E2E.time() - entered > 3 then
        started = true
        E2E.player = player
        E2E.log("scenario", case.scenario)
        local ok, why = pcall(dofile, "e2e_scenario.lua")
        if not ok then E2E.log("ERROR", why) end
    end
    if E2E.frame then
        local ok, why = pcall(function()
            game.agent_set_hit_points(player, 100, 0)
            E2E.frame()
        end)
        if not ok then
            E2E.frame = nil
            E2E.log("ERROR", why)
        end
    end
    return false
end)
E2E.log("ready")
