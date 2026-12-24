function flatten(obj)
    local chain, cur = {}, obj
    while cur do
        table.insert(chain, cur)
        local mt = getmetatable(cur)
        cur = mt and mt.__index
        if type(cur) ~= "table" then break end
    end

    local result = {}
    for i = #chain, 1, -1 do
        for k, v in pairs(chain[i]) do
            if type(v) ~= "function" and k:sub(1, 2) ~= "__" then
                result[k] = v
            end
        end
    end
    return result
end
