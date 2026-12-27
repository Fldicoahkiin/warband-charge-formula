-- 演示录制：摆好坐骑和步兵，逐个镜头冲锋，每帧把镜头、人马的位置和速度写进 film.txt，供 demo/render 叠加。
-- 由 record.ps1 作为实战测试的一个场景运行。每行以 | 分隔，第一段是类型：
--   O 起始时刻   C 镜头切换的时刻   S 镜头开始：时刻、名字、公式   T 镜头里的坐骑：编号、冲撞
--   F 一帧：时刻、镜头位置和朝向，之后每段一个人或马：编号、类型、x、y、z、朝向、速度
--   H 撞击：时刻、坐骑、受撞者
-- 坐骑没起跑或撞到的人不够时会重拍，同名的镜头以最后一次为准。
local STEPPE, COURSER, WARHORSE, CHARGER = 144, 146, 149, 150
local CHARGE = { [STEPPE] = 8, [COURSER] = 12, [WARHORSE] = 28, [CHARGER] = 32 }
local START = 26  -- 助跑距离，米
local HOLD = 2.2  -- 坐骑离步兵这么近时才放开他

local X, Y = E2E.field(24, 84, 65)
game.set_fixed_point_multiplier(1000)
local out = assert(io.open("film.txt", "w"))
local function put(...) out:write(string.format(...), "\n") end
put("O|%.4f", E2E.time())

local riders, foes = {}, {}
for id in game.agentsI() do
    if game.agent_is_human(id) and game.agent_is_alive(id) and id ~= E2E.player then
        if game.agent_is_ally(id) then
            if game.agent_get_horse(0, id) >= 0 then riders[#riders + 1] = id end
        elseif game.agent_get_horse(0, id) < 0 then
            foes[#foes + 1] = id
        end
    end
end
E2E.logf("FILM %d riders, %d foes", #riders, #foes)

-- 步兵用长矛刺中马的正面，引擎会让马急停，和冲撞公式无关。收走长柄武器，只留下撞击的影响。
local POLEARM = 4
for _, id in ipairs(foes) do
    for slot = 0, 3 do
        local item = game.agent_get_item_slot(0, id, slot)
        if item >= 0 and game.item_get_type(0, item) == POLEARM then game.agent_unequip_item(id, item, slot + 1) end
    end
end

---------------------------------------------------------------- 镜头

local camera
local function look(x, y, z, tx, ty, tz)
    local dx, dy, dz = tx - x, ty - y, tz - z
    camera = game.pos.new()
    camera:rotZ(math.deg(math.atan2(-dx, dy)))
    camera:rotX(math.deg(math.atan2(dz, math.sqrt(dx * dx + dy * dy))))
    camera.o.x, camera.o.y, camera.o.z = x, y, z
end

-- 跟在坐骑侧面，side 为负在西侧
local function follow(side, ahead, up)
    return function(lane)
        local at = E2E.position(lane.horse)
        local z = E2E.ground(at.x, at.y)
        look(X + side, at.y + ahead, math.max(z, E2E.ground(X + side, at.y + ahead)) + up, at.x, at.y + 1.2, z + 1.1)
    end
end

-- 固定机位
local function fixed(x, y, up, tx, ty, tup)
    return function()
        look(X + x, Y + y, E2E.ground(X + x, Y + y) + up, X + tx, Y + ty, E2E.ground(X + tx, Y + ty) + tup)
    end
end

---------------------------------------------------------------- 分镜

-- lanes 里每项是一条冲锋路线：x 偏移、坐骑、步兵的 y；limit 限制坐骑的速度，km/h；walk 让步兵走动，正数迎面。
-- need 是每条路线至少要撞到几个人
local function column(count, gap)
    local list = {}
    for i = 1, count do list[i] = START + (i - 1) * gap end
    return list
end
local EIGHT, FIVE = column(8, 4), column(5, 4)
local shots = {
    -- 用人最多的放在最前面，后面的镜头里会有人阵亡
    { name = "wall_vanilla", formula = "vanilla", seconds = 10, camera = fixed(-20, 22, 7, 2, 32, 0.5), wall = 4 },
    { name = "wall_energy", formula = "energy", seconds = 10, camera = fixed(-20, 22, 7, 2, 32, 0.5), wall = 4 },
    { name = "column_vanilla", need = 4, formula = "vanilla", seconds = 9, camera = follow(-8, 1, 2.2), lanes = { { x = 0, item = CHARGER, foes = EIGHT } } },
    { name = "column_energy", need = 5, formula = "energy", seconds = 9, camera = follow(-8, 1, 2.2), lanes = { { x = 0, item = CHARGER, foes = EIGHT } } },
    { name = "slow_vanilla", need = 3, formula = "vanilla", seconds = 11, camera = follow(-7, 1, 2), lanes = { { x = 0, item = CHARGER, limit = 17, foes = column(3, 5) } } },
    { name = "slow_energy", formula = "energy", seconds = 11, camera = follow(-7, 1, 2), lanes = { { x = 0, item = CHARGER, limit = 17, foes = column(3, 5) } } },
    {
        name = "horses", need = 1, formula = "energy", seconds = 9, camera = fixed(-17, 44, 6.5, 0, 31, 0),
        lanes = {
            { x = -7.5, item = STEPPE, foes = FIVE }, { x = -2.5, item = COURSER, foes = FIVE },
            { x = 2.5, item = WARHORSE, foes = FIVE }, { x = 7.5, item = CHARGER, foes = FIVE },
        },
    },
    {
        name = "relative", formula = "energy", seconds = 9, camera = fixed(-13, 38, 4, 0, 34, 0.8),
        lanes = { { x = -3, item = COURSER, foes = { 50 }, walk = 4 }, { x = 3, item = COURSER, foes = { START - 6 }, walk = -4 } },
    },
    { name = "rear_on", formula = "stop_on", seconds = 8, camera = follow(-6.5, 1.5, 1.8), lanes = { { x = 0, item = COURSER, foes = { START } } } },
    { name = "rear_off", formula = "stop_off", seconds = 8, camera = follow(-6.5, 1.5, 1.8), lanes = { { x = 0, item = COURSER, foes = { START } } } },
}
-- 六骑并排冲四排步兵
for _, shot in ipairs(shots) do
    if shot.wall then
        shot.lanes = {}
        for i = 1, 6 do
            local list = {}
            for row = 1, shot.wall do list[row] = START + (row - 1) * 2.5 end
            shot.lanes[i] = { x = (i - 3.5) * 2.4, item = i % 2 == 0 and CHARGER or WARHORSE, foes = list }
        end
    end
end

---------------------------------------------------------------- 逐帧

local real_camera = game.mission_cam_set_position
local n, state, since, shot, cast, struck = 0, "next", 0, nil, {}, {}
local retake = false

local function hold(foe, lane)
    game.agent_set_hit_points(foe.id, 100, 0)
    game.agent_set_speed_limit(foe.id, 0)
    -- 坐骑会稍微偏离路线，让他跟着对准
    local aside = lane.horse and E2E.position(lane.horse).x - X - lane.x or 0
    game.agent_set_position(foe.id, E2E.pose(X + lane.x + math.max(-2, math.min(2, aside)), Y + foe.y, 180))
end

local function write_frame(now)
    local o, f, u = camera.o, camera.rot.f, camera.rot.u
    local parts = { string.format("F|%.4f|%.3f,%.3f,%.3f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f", now, o.x, o.y, o.z, f.x, f.y, f.z, u.x, u.y, u.z) }
    for id, kind in pairs(cast) do
        game.agent_get_position(120, id)
        local p = game.preg[120]
        parts[#parts + 1] = string.format(
            "%d,%s,%.3f,%.3f,%.3f,%.4f,%.3f",
            id, kind, p.o.x, p.o.y, p.o.z, math.atan2(-p.rot.f.x, p.rot.f.y), E2E.speed(id)
        )
    end
    put("%s", table.concat(parts, "|"))
end

game.mission_cam_set_mode(1, 0, 0)
game.mission_cam_set_aperture(75)
fixed(-20, 30, 6, 0, 30, 1)()

E2E.frame = function()
    local now = E2E.time()
    for id in game.agentsI() do
        local used = id == E2E.player
        for _, list in ipairs({ riders, foes }) do
            for i = 1, 24 do used = used or list[i] == id end
        end
        for _, rider in ipairs(riders) do used = used or game.agent_get_horse(0, rider) == id end
        if not used and game.agent_is_alive(id) then game.agent_fade_out(id) end
    end

    if state == "next" then
        n = n + 1
        shot = shots[n]
        if not shot then
            out:close()
            return E2E.finish(1, 0)
        end
        E2E.formula(shot.formula)
        state, since = "formula", now
    elseif state == "formula" and E2E.formula_ready() and now - since > 1.5 then
        cast, struck = {}, {}
        for i = #foes, 1, -1 do
            if not game.agent_is_alive(foes[i]) then table.remove(foes, i) end
        end
        local used_foes, wanted = 0, 0
        for _, lane in ipairs(shot.lanes) do wanted = wanted + #lane.foes end
        if #foes < wanted then error(shot.name .. " needs " .. wanted .. " foes, only " .. #foes .. " are left") end
        for i, lane in ipairs(shot.lanes) do
            lane.rider, lane.line, lane.hits = riders[i], {}, 0
            lane.horse = E2E.mount(lane.rider, lane.item)
            cast[lane.horse], cast[lane.rider] = "h", "r"
            for k, y in ipairs(lane.foes) do
                used_foes = used_foes + 1
                lane.line[k] = { id = foes[used_foes], y = y }
                cast[foes[used_foes]] = "v"
            end
        end
        shot.used_foes = used_foes
        state, since = "settle", now
        put("C|%.4f", now)
    elseif state == "settle" or state == "run" then
        for _, lane in ipairs(shot.lanes) do
            game.agent_set_hit_points(lane.rider, 100, 0)
            game.agent_set_hit_points(lane.horse, 100, 0)
            if state == "settle" then
                E2E.place(lane.rider, X + lane.x, Y, 0)
                game.agent_set_speed_limit(lane.rider, lane.limit or 200)
                lane.sent = 0
                for _, foe in ipairs(lane.line) do foe.free = false end
            end
            local at = E2E.position(lane.horse)
            -- 不断把目的地放到正前方，坐骑才会沿着路线跑；离得太近骑手会提前减速
            if state == "run" and now > lane.sent + 0.5 then
                lane.sent = now
                E2E.send(lane.rider, X + lane.x, at.y + 60)
            end
            if state == "run" and at.y < Y + 2 and now - since > 1.8 then retake = true end
            for _, foe in ipairs(lane.line) do
                if game.agent_is_alive(foe.id) then game.agent_set_hit_points(foe.id, 100, 0) end
                if not foe.free then
                    local near = Y + foe.y - at.y < HOLD
                    if state == "run" and (near or lane.walk) then
                        foe.free = true
                        if lane.walk then game.agent_set_speed_limit(foe.id, math.abs(lane.walk) * 3.6) end
                    else
                        hold(foe, lane)
                    end
                elseif E2E.struck[foe.id] and not struck[foe.id] then
                    struck[foe.id] = true
                    lane.hits = lane.hits + 1
                    put("H|%.4f|%d|%d", E2E.struck[foe.id], lane.horse, foe.id)
                end
                if not foe.free then E2E.struck[foe.id] = nil end
                if foe.free and lane.walk and not struck[foe.id] then E2E.send(foe.id, at.x, lane.walk > 0 and Y - 5 or Y + 82) end
            end
        end
        if state == "settle" and now - since > 1.2 then
            state, since = "run", now
            put("S|%.4f|%s|%s", now, shot.name, shot.formula)
            for _, lane in ipairs(shot.lanes) do put("T|%d|%d", lane.horse, CHARGE[lane.item]) end
            E2E.logf("FILM shot %s", shot.name)
        elseif state == "run" and (retake or now - since > shot.seconds) then
            for _, lane in ipairs(shot.lanes) do retake = retake or lane.hits < (shot.need or 1) end
            shot.takes = (shot.takes or 0) + 1
            E2E.logf("FILM %s take %d: %s", shot.name, shot.takes, retake and "again" or "good")
            if retake and shot.takes < 8 then n = n - 1 end
            retake, state = false, "next"
        end
    end

    -- 不上场的人站到镜头后面
    local first = state == "settle" or state == "run"
    for i = 1, #riders do
        if not (first and shot.lanes[i]) then E2E.place(riders[i], X - 40 - i * 2, Y - 6, 0) end
    end
    for i = 1, #foes do
        if not (first and i <= shot.used_foes) then
            game.agent_set_hit_points(foes[i], 100, 0)
            game.agent_set_position(foes[i], E2E.pose(X - 40 - i * 1.5, Y - 14, 180))
        end
    end
    E2E.place(E2E.player, X - 44, Y - 20, 0)

    -- 换公式时镜头停在原处，人马就位的那一帧才切过去
    if state == "settle" or state == "run" then shot.camera(shot.lanes[1]) end
    if camera then
        real_camera(camera)
        if state == "run" then write_frame(now) end
    end
end
