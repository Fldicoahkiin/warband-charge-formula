-- 用不同的马和公式各撞几个敌兵，读出撞击前后坐骑的速度，与公式应有的比例对照。
-- 公式在 tests/e2e/formulas.ini，每一轮都由 run.ps1 改写配置文件，所以同时验证了不重启就生效。
local CHARGER, COURSER, STEPPE = 150, 146, 144  -- 原版物品编号，冲撞分别是 32、12、8
local GAP, RUN = 6, 30                          -- 两个敌兵的间隔、助跑距离，米
local REACH = 0.8                               -- 坐骑和人的碰撞胶囊半径之和，米
local MOVING = 3                                -- 迎面走来的敌兵的速度上限

local X, Y = E2E.field(8, 80)
E2E.place(E2E.player, X + 12, Y + RUN, 90)
local passed, failed = 0, 0
local function check(ok, ...)
    if ok then passed = passed + 1 else failed = failed + 1 end
    E2E.log(ok and "PASS" or "FAIL", string.format(...))
end

local rider, foes = nil, {}
for id in game.agentsI() do
    if game.agent_is_human(id) and game.agent_is_alive(id) and id ~= E2E.player then
        if game.agent_is_ally(id) then
            if not rider and game.agent_get_horse(0, id) >= 0 then rider = id end
        elseif game.agent_get_horse(0, id) < 0 then
            foes[#foes + 1] = id
        end
    end
end
while #foes > 16 do table.remove(foes) end
if not rider or #foes < 4 then
    E2E.log("ERROR", "not enough agents for the scenario")
    return
end

-- expect 给出应有的保留比例，v 是撞前的相对速度；stops 表示坐骑应当人立停下
local rounds = {
    { formula = "vanilla", horse = CHARGER, expect = function() return 0.7 end },
    { formula = "keep_0", horse = CHARGER, expect = function() return 0 end },
    { formula = "keep_50", horse = CHARGER, expect = function() return 0.5 end },
    { formula = "keep_100", horse = CHARGER, expect = function() return 1 end },
    { formula = "by_charge", horse = CHARGER, expect = function() return 0.02 * 32 end },
    { formula = "by_charge", horse = COURSER, expect = function() return 0.02 * 12 end },
    { formula = "by_speed", horse = COURSER, expect = function(v) return v / 20 end },
    { formula = "by_speed", horse = COURSER, moving = true, expect = function(v) return v / 20 end },
    { formula = "keep_20_rear", horse = CHARGER, stops = true },
    { formula = "keep_20", horse = CHARGER, expect = function() return 0.2 end },
}

local function hold(id, x, y)
    E2E.struck[id] = nil
    game.agent_set_hit_points(id, 100, 0)
    game.agent_set_speed_limit(id, 0)
    game.agent_set_position(id, E2E.pose(x, y, 180))
end

-- 场上只留玩家、骑手和 foes 里的敌兵，返回是否已经清空
local function clear_field()
    local clear = true
    for id in game.agentsI() do
        local keep = id == E2E.player or id == rider or id == game.agent_get_horse(0, rider)
        for _, foe in ipairs(foes) do keep = keep or foe == id end
        if not keep and game.agent_is_alive(id) then
            clear = false
            game.agent_fade_out(id)
        end
    end
    return clear
end

local n, state, since, sent = 0, "next", 0, 0
local since_done, horse, line, track

-- 坐骑一直在加速，所以在受击前后几帧里找落差最大的相邻两帧
local function measure(round, foe)
    local before, after = track[foe.hit].speed, track[foe.hit].speed
    for i = foe.hit - 3, foe.hit + 1 do
        local v, next_v = track[i].speed, track[i + 1].speed
        if v - next_v > before - after then before, after = v, next_v end
    end
    if round.stops then
        check(track[#track].speed < 0.6, "%s: %.2f m/s, the horse stops", round.formula, before)
        return
    end
    -- 敌兵看见马冲过来会后退，相对速度要减去他自己的速度
    local closing = before - foe.speed
    local expected = round.expect(closing)
    -- 只损失正对着他的那部分速度。撞偏的距离除以两人碰撞胶囊的半径和，就是侧滑部分的占比
    local kept = after / before
    local sliding = math.min(1, foe.aside / REACH + 0.05)
    local most = math.sqrt(expected ^ 2 + sliding ^ 2) + 0.05
    check(
        kept > expected - 0.05 and kept < most,
        "%s, item %d, relative speed %.2f, %.2f m off centre: %.2f -> %.2f m/s, kept %.2f, expected %.2f",
        round.formula, round.horse, closing, foe.aside, before, after, kept, expected
    )
end

-- 他偏离坐骑行进路线多远，米
local function aside(horse_at, foe_at)
    local from = track[math.max(1, #track - 10)]
    local dx, dy = horse_at.x - from.x, horse_at.y - from.y
    local moved = math.sqrt(dx * dx + dy * dy)
    if moved < 0.05 then return 0 end
    return math.abs(dx * (foe_at.y - horse_at.y) - dy * (foe_at.x - horse_at.x)) / moved
end

local function finish_round(round)
    local measured = 0
    for _, foe in ipairs(line) do
        -- 速度太低时引擎不算撞击
        local fair = foe.hit and foe.hit > 3 and track[foe.hit + 2] and track[foe.hit - 3].speed > 5
        -- 人立规则看的是剩下的总速度，擦边撞上时不一定触发
        if fair and not (round.stops and foe.aside > 0.1) then
            measured = measured + 1
            measure(round, foe)
        end
    end
    return measured > 0
end

E2E.frame = function()
    local now = E2E.time()
    clear_field()
    for i = #foes, 1, -1 do
        if not game.agent_is_alive(foes[i]) then table.remove(foes, i) end
    end
    for i, foe in ipairs(foes) do
        local busy = line and (foe == line[1].id or foe == line[2].id)
        if not busy then hold(foe, X + 20 + i * 2, Y) end
    end
    local round = rounds[n]
    if state == "next" then
        n = n + 1
        round = rounds[n]
        if not round then return E2E.finish(passed, failed) end
        line = nil
        E2E.formula(round.formula)
        state, since = "formula", now
    elseif state == "formula" then
        if E2E.formula_ready() and now - since > 1.5 then state = "mount" end
    elseif state == "mount" then
        horse = E2E.mount(rider, round.horse)
        line, track = {}, {}
        if #foes < 2 then error("ran out of foes") end
        for i = 1, 2 do line[i] = { id = foes[i], y = Y + RUN + (i - 1) * GAP + (round.moving and 8 or 0), speed = 0 } end
        state, since = "settle", now
    elseif state == "settle" then
        game.agent_set_hit_points(rider, 100, 0)
        E2E.place(rider, X, Y, 0)
        for _, foe in ipairs(line) do hold(foe.id, X, foe.y) end
        if now - since > 0.7 then
            state, since, sent = "run", now, 0
        end
    elseif state == "run" then
        local at = E2E.position(horse)
        track[#track + 1] = { t = now, speed = E2E.speed(horse), x = at.x, y = at.y }
        if at.y < Y + 2 and now > sent + 0.5 then
            sent = now
            E2E.send(rider, X, Y + 78)
        end
        -- 换马之后偶尔不肯起跑，重新上马再来
        if at.y < Y + 2 and now - since > 2 then
            state = "mount"
            return
        end
        local done = true
        for _, foe in ipairs(line) do
            if not foe.hit then
                done = false
                local p = E2E.position(foe.id)
                if not E2E.struck[foe.id] then foe.aside = aside(at, p) end
                if E2E.struck[foe.id] then
                    foe.hit = #track
                elseif foe.y - at.y < 2.5 or (round.moving and at.y > Y + 12) then
                    -- 放开他，记下他沿路线方向的速度
                    if round.moving and not foe.walking then
                        foe.walking = true
                        game.agent_set_speed_limit(foe.id, MOVING * 10)
                        E2E.send(foe.id, X, Y - 5)
                    end
                    foe.path = foe.path or {}
                    table.insert(foe.path, { t = now, y = p.y })
                    local from = foe.path[math.max(1, #foe.path - 5)]
                    if now > from.t then foe.speed = (p.y - from.y) / (now - from.t) end
                    foe.y = p.y
                else
                    hold(foe.id, at.x, foe.y)  -- 马会偏离直线，让他一直站在正前方
                end
            end
        end
        if done and not since_done then since_done = now end
        if now - since > 7 or (since_done and now - since_done > 0.6) then
            since_done = nil
            if finish_round(round) then
                state = "next"
            else
                -- AI 骑手有时会在人前自己减速，没有撞成就再来一次
                round.tries = (round.tries or 0) + 1
                E2E.logf("retry %s: the horse never hit anyone at speed", round.formula)
                state = round.tries < 4 and "mount" or "next"
                if state == "next" then check(false, "%s: no hit in %d tries", round.formula, round.tries) end
            end
        end
    end
end
