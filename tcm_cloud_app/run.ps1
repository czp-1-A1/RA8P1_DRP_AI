$ErrorActionPreference = "Stop"

Set-Location $PSScriptRoot

if (-not (Test-Path ".\.venv\Scripts\python.exe")) {
    python -m venv .venv
}

.\.venv\Scripts\python.exe -m pip install -r requirements.txt

$env:APP_HOST = "0.0.0.0"
$env:APP_PORT = "5000"
$env:BASE_URL = "http://172.20.10.6:5000"

.\.venv\Scripts\python.exe app.py
