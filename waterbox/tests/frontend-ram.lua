-- The frontend half of the Odin core's tests: run the core inside Chimera's
-- window for the frames of the project's movie, then write the board's
-- Master RAM, for run-frontend.sh to compare with the native run's.
--
-- The job file named by MINIHAWK_JOB says:
--   frames=<how many frames>  out=<the RAM, binary>  meta=<status and hashes>
--   shot=<optional screenshot>
local DOMAIN = "Master RAM"

local function writeAll(path, data)
	local f = assert(io.open(path, "wb"))
	f:write(data)
	f:close()
end

local meta = {}
local function finish(status, detail)
	local lines = {
		"status=" .. status,
		"detail=" .. (detail or ""),
		"frames=" .. (meta.frames or 0),
		"lag=" .. (meta.lag or 0),
		"ramsize=" .. (meta.ramsize or 0),
		"ramhash=" .. (meta.ramhash or ""),
	}
	if meta.metaPath then writeAll(meta.metaPath, table.concat(lines, "\n") .. "\n") end
	client.exit()
end

local function main()
	local jobPath = os.getenv("MINIHAWK_JOB")
	if jobPath == nil then error("MINIHAWK_JOB env var not set") end
	local job = {}
	for line in io.lines(jobPath) do
		local k, v = line:match("^([^=]+)=(.*)$")
		if k then job[k] = v end
	end
	meta.metaPath = job.meta
	if emu.getcorename() ~= "Odin" then finish("ERROR", "wrong core: " .. tostring(emu.getcorename())) end
	pcall(function() client.speedmode(6400) end)
	local frames = tonumber(job.frames) or 120
	for _ = 1, frames do emu.frameadvance() end
	meta.frames = emu.framecount()
	meta.lag = emu.lagcount()
	memory.usememorydomain(DOMAIN)
	meta.ramsize = memory.getcurrentmemorydomainsize()
	meta.ramhash = memory.hash_region(0, meta.ramsize, DOMAIN)
	if job.shot ~= nil and job.shot ~= "" then client.screenshot(job.shot) end
	local ram = memory.read_bytes_as_array(0, meta.ramsize, DOMAIN)
	local chunks = {}
	for i = 1, #ram do chunks[i] = string.char(ram[i]) end
	writeAll(job.out, table.concat(chunks))
	finish("OK", "")
end

local ok, err = xpcall(main, debug.traceback)
if not ok then finish("ERROR", (tostring(err):gsub("%s+", " "))) end
