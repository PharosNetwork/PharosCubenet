-- post_echo.lua

wrk.method = "POST"
wrk.body   = '{"message": "benchmark test from wrk", "id": 12345, "timestamp": "2026-03-11"}'
wrk.headers["Content-Type"] = "application/json"
wrk.headers["Connection"]   = "keep-alive"
