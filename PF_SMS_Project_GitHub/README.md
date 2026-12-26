# Student Management System (SMS) — GitHub-Safe Edition

This folder (`PF_SMS_Project_GitHub`) is configured so **API keys, passwords, encryption keys, compiled `.exe` files, and `.enc`/`.bin` files are hidden from GitHub** via `.gitignore`.

## How Secrets & API Keys Are Hidden

1. **No hardcoded secrets in C++ source code**: `src/main.cpp` loads `ADMIN_USERNAME`, `ADMIN_PASSWORD`, `DEFAULT_USER_PIN`, `ENCRYPTION_KEY`, and `API_KEY` at runtime from `config/secrets.env` (or `.env`).
2. **`.gitignore` protection**:
   - `config/secrets.env`, `.env`, `*.env`, `*.key`, `*.pem` are excluded from Git tracking.
   - `config/secrets.env.example` (with safe placeholder values) IS included so anyone cloning your repo knows what keys to set.
   - `*.exe`, `.vs/`, `data/*.bin`, and `data/*.enc` are also excluded.

## First-Time Setup After Cloning

```powershell
copy config\secrets.env.example config\secrets.env
# Edit config\secrets.env with your own passwords / API keys
g++ -std=c++17 -Wall -Wextra src/main.cpp -o sms_app.exe -lws2_32
.\sms_app.exe
```

## Safe GitHub Upload Commands

```powershell
cd "D:\coding folder\PF_SMS_Project_GitHub"
git init
git status   # Confirm config/secrets.env and sms_app.exe do NOT appear!
git add .
git commit -m "Initial commit: C++ SMS backend with light-CSS GUI"
git branch -M main
git remote add origin https://github.com/YOUR_USERNAME/YOUR_REPO.git
git push -u origin main
```
