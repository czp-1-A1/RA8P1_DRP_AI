from __future__ import annotations

import json
import os
import secrets
import sqlite3
import time
import io
from pathlib import Path
from typing import Any
from urllib.parse import quote

from flask import Flask, abort, jsonify, make_response, redirect, render_template_string, request, url_for


APP_ROOT = Path(__file__).resolve().parent
DATA_DIR = APP_ROOT / "data"
REPORTS_FILE = DATA_DIR / "reports.json"
PATIENTS_FILE = DATA_DIR / "patients.json"
PENDING_RECORD_FILE = DATA_DIR / "pending_record.json"
RUNTIME_STATE_FILE = DATA_DIR / "runtime_state.json"
DB_FILE = DATA_DIR / "tcm_cloud.db"

HOST = os.getenv("APP_HOST", "0.0.0.0")
PORT = int(os.getenv("APP_PORT", "5000"))
BASE_URL = os.getenv("BASE_URL", "http://172.20.10.6:5000")

app = Flask(__name__)


HOME_TEMPLATE = """
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>中医四诊本地云端联调</title>
  <style>
    :root {
      --bg: #f5efe6;
      --panel: #fffaf3;
      --line: #dfd0bb;
      --ink: #2f271f;
      --muted: #6d6359;
      --accent: #8b4a27;
    }
    * { box-sizing: border-box; }
    body {
      margin: 0;
      color: var(--ink);
      font-family: "Microsoft YaHei", "PingFang SC", sans-serif;
      background: #f7f7f7;
    }
    .wrap {
      width: min(1180px, calc(100% - 28px));
      margin: 24px auto 40px;
    }
    .hero, .panel {
      background: var(--panel);
      border: 1px solid var(--line);
      border-radius: 18px;
      box-shadow: none;
    }
    .hero {
      padding: 24px;
      margin-bottom: 18px;
    }
    .hero h1 {
      margin: 0 0 8px;
      font-size: 30px;
    }
    .hero p {
      margin: 0;
      color: var(--muted);
      line-height: 1.7;
    }
    .grid {
      display: grid;
      grid-template-columns: 1.15fr 0.85fr;
      gap: 18px;
    }
    .panel {
      padding: 20px;
    }
    h2 {
      margin: 0 0 14px;
      font-size: 21px;
    }
    .hint {
      margin-bottom: 12px;
      color: var(--muted);
      line-height: 1.7;
      font-size: 14px;
    }
    .status {
      display: inline-block;
      padding: 6px 10px;
      border-radius: 999px;
      background: #f1e3cf;
      color: #7b4f2b;
      font-size: 13px;
      margin-right: 8px;
      margin-bottom: 8px;
    }
    .card {
      border: 1px solid var(--line);
      border-radius: 14px;
      padding: 14px;
      background: #fff;
      margin-top: 12px;
    }
    .title {
      font-weight: 700;
      margin-bottom: 8px;
    }
    .meta {
      color: var(--muted);
      font-size: 14px;
      line-height: 1.7;
    }
    pre {
      white-space: pre-wrap;
      word-break: break-word;
      background: #fff;
      border: 1px dashed var(--line);
      border-radius: 12px;
      padding: 12px;
      font-size: 13px;
      line-height: 1.6;
      margin: 0;
    }
    .empty {
      color: var(--muted);
      font-size: 14px;
    }
    a {
      color: var(--accent);
      text-decoration: none;
    }
    form {
      display: grid;
      gap: 12px;
    }
    .field span {
      display: block;
      margin-bottom: 6px;
      font-size: 14px;
      color: var(--muted);
    }
    input, select {
      width: 100%;
      padding: 10px 12px;
      border: 1px solid var(--line);
      border-radius: 10px;
      background: #fff;
    }
    button {
      padding: 12px 14px;
      border: 0;
      border-radius: 12px;
      background: var(--accent);
      color: #fff;
      font-size: 15px;
      font-weight: 700;
      cursor: pointer;
    }
    @media (max-width: 920px) {
      .grid { grid-template-columns: 1fr; }
    }
  </style>
</head>
<body>
  <div class="wrap">
    <section class="hero">
      <h1>中医四诊本地云端联调</h1>
      <p>现在你只需要在这个页面里改待上传记录，RA6M5 上电后会先获取这条记录，再通过 ESP32-C3 上传到后端。这样就不用每次改代码重新编译了。</p>
    </section>

    <div class="grid">
      <section class="panel">
        <h2>待上传记录</h2>
        <div class="hint">
          <span class="status">板子拉取接口: GET /api/test-record</span>
          <span class="status">上传接口: POST /api/upload-record</span>
        </div>
        <form method="post" action="{{ url_for('ui_pending_record') }}">
          <div class="field">
            <span>设备编号</span>
            <input type="text" name="device_id" value="{{ pending.device_id }}">
          </div>
          <div class="field">
            <span>手机号</span>
            <input type="text" name="phone" value="{{ pending.phone }}">
          </div>
          <div class="field">
            <span>性别</span>
            <select name="gender">
              <option value="male" {% if pending.gender == "male" %}selected{% endif %}>male</option>
              <option value="female" {% if pending.gender == "female" %}selected{% endif %}>female</option>
            </select>
          </div>
          <div class="field">
            <span>年龄</span>
            <input type="text" name="age" value="{{ pending.age }}">
          </div>
          <div class="field">
            <span>睡眠</span>
            <input type="text" name="sleep" value="{{ pending.sleep }}">
          </div>
          <div class="field">
            <span>疲劳</span>
            <input type="text" name="fatigue" value="{{ pending.fatigue }}">
          </div>
          <div class="field">
            <span>综合倾向</span>
            <input type="text" name="main_tendency" value="{{ pending.main_tendency }}">
          </div>
          <button type="submit">提交并上传</button>
        </form>
        <div class="card">
          <div class="title">当前下发给板子的 JSON</div>
          <pre>{{ pending_json }}</pre>
        </div>
        <div class="card">
          <div class="title">板端拉取状态</div>
          <div class="meta">
            最近一次拉取时间: {{ runtime.last_fetch_time or '还没有记录' }}<br>
            最近一次拉取来源: {{ runtime.last_fetch_remote or '还没有记录' }}<br>
            拉取次数: {{ runtime.fetch_count }}
          </div>
        </div>
      </section>

      <section class="panel">
        <h2>最近上传记录</h2>
        {% if records %}
          {% for record in records %}
          <div class="card">
            <div class="title"><a href="/ui/report/{{ record.record_id }}">{{ record.record_id }}</a></div>
            <div class="meta">
              设备: {{ record.device_id }}<br>
              手机: {{ record.phone }}<br>
              性别: {{ record.gender }} / 年龄: {{ record.age }}<br>
              当前倾向: {{ record.last_summary.main_tendency }}<br>
              上传来源: {{ record.upload_remote or 'unknown' }}
            </div>
          </div>
          {% endfor %}
        {% else %}
          <p class="empty">还没有收到上传记录。</p>
        {% endif %}
      </section>
    </div>
  </div>
</body>
</html>
"""


PORTAL_TEMPLATE = """
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>四诊系统入口</title>
  <style>
    body {
      margin: 0;
      min-height: 100vh;
      display: grid;
      place-items: center;
      background: #f7f7f7;
      color: #222;
      font-family: "Microsoft YaHei", "PingFang SC", sans-serif;
    }
    .wrap {
      width: min(480px, calc(100% - 28px));
      padding: 22px;
      border: 1px solid #ddd;
      border-radius: 14px;
      background: #fff;
    }
    h1 { margin: 0 0 10px; font-size: 24px; }
    p { color: #666; line-height: 1.7; }
    a {
      display: block;
      margin-top: 12px;
      padding: 13px 14px;
      border-radius: 10px;
      background: #8b4a27;
      color: #fff;
      text-decoration: none;
      text-align: center;
      font-weight: 700;
    }
    a.secondary {
      background: #eee;
      color: #222;
    }
  </style>
</head>
<body>
  <main class="wrap">
    <h1>四诊系统入口</h1>
    <p>患者手机端请进入手机号登录；终端调试时再进入信息填写界面。</p>
    <a href="/mobile">手机端：手机号登录查看报告</a>
    <a class="secondary" href="/terminal">终端端：填写并上传检测信息</a>
  </main>
</body>
</html>
"""


REPORT_TEMPLATE = """
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>{{ report.record_id }}</title>
  <style>
    body {
      margin: 0;
      background: #f6f0e7;
      color: #2f271f;
      font-family: "Microsoft YaHei", "PingFang SC", sans-serif;
    }
    .wrap {
      width: min(920px, calc(100% - 28px));
      margin: 24px auto 40px;
      padding: 24px;
      border-radius: 18px;
      border: 1px solid #dfd0bb;
      background: #fffaf3;
      box-shadow: 0 18px 40px rgba(67, 46, 28, 0.08);
    }
    a {
      color: #8b4a27;
      text-decoration: none;
    }
    h1 {
      margin: 12px 0 8px;
    }
    .meta {
      color: #6d6359;
      line-height: 1.7;
    }
    .block {
      margin-top: 18px;
    }
    .card {
      margin-top: 10px;
      padding: 14px;
      border-radius: 12px;
      border: 1px solid #dfd0bb;
      background: #fff;
    }
    pre {
      white-space: pre-wrap;
      word-break: break-word;
      margin: 0;
      font-size: 13px;
      line-height: 1.6;
    }
  </style>
</head>
<body>
  <div class="wrap">
    <a href="{{ back_url or '/' }}">{{ back_text or '返回首页' }}</a>
    <h1>{{ report.record_id }}</h1>
    <div class="meta">
      设备: {{ report.device_id }}<br>
      用户: {{ report.user_id }}<br>
      手机: {{ report.phone }}<br>
      性别: {{ report.gender }} / 年龄: {{ report.age }}<br>
      时间: {{ report.last_summary.time }}
    </div>

    <div class="block">
      <strong>本次结论</strong>
      <div class="card">{{ report.last_summary.main_tendency }}</div>
    </div>

    <div class="block">
      <strong>{{ report["compare_summary"]["title"] }}</strong>
      <div class="card">
        {% for item in report["compare_summary"]["items"] %}
        <div>{{ item }}</div>
        {% endfor %}
      </div>
    </div>

    <div class="block">
      <strong>二维码链接</strong>
      <div class="card"><a href="{{ report.qrcode_url }}">{{ report.qrcode_url }}</a></div>
    </div>

    <div class="block">
      <strong>原始上传数据</strong>
      <div class="card"><pre>{{ report.request_json }}</pre></div>
    </div>
  </div>
</body>
</html>
"""


PATIENT_TEMPLATE = """
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Patient {{ patient.phone }}</title>
  <style>
    body {
      margin: 0;
      background: #f6f0e7;
      color: #2f271f;
      font-family: "Microsoft YaHei", "PingFang SC", sans-serif;
    }
    .wrap {
      width: min(920px, calc(100% - 28px));
      margin: 24px auto 40px;
      padding: 24px;
      border-radius: 18px;
      border: 1px solid #dfd0bb;
      background: #fffaf3;
      box-shadow: 0 18px 40px rgba(67, 46, 28, 0.08);
    }
    a { color: #8b4a27; text-decoration: none; }
    .meta { color: #6d6359; line-height: 1.8; }
    .card {
      margin-top: 12px;
      padding: 14px;
      border-radius: 12px;
      border: 1px solid #dfd0bb;
      background: #fff;
    }
  </style>
</head>
<body>
  <div class="wrap">
    <a href="/">返回首页</a>
    <h1>患者档案 {{ patient.phone }}</h1>
    <div class="meta">
      用户ID: {{ patient.user_id }}<br>
      性别/年龄: {{ patient.gender }} / {{ patient.age }}<br>
      首次建档: {{ patient.first_seen }}<br>
      最近更新: {{ patient.last_seen }}<br>
      历史记录数: {{ records|length }}
    </div>
    <h2>历史记录</h2>
    {% for record in records %}
    <div class="card">
      <strong><a href="/ui/report/{{ record.record_id }}">{{ record.record_id }}</a></strong><br>
      时间: {{ record.last_summary.time }}<br>
      结论: {{ record.last_summary.main_tendency }}
    </div>
    {% endfor %}
  </div>
</body>
</html>
"""


MOBILE_LOGIN_TEMPLATE = """
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="theme-color" content="#8b4a27">
  <link rel="manifest" href="/mobile/manifest.json">
  <title>四诊报告登录</title>
  <style>
    body {
      margin: 0;
      min-height: 100vh;
      display: grid;
      place-items: center;
      background: #f7f7f7;
      color: #2f271f;
      font-family: "Microsoft YaHei", "PingFang SC", sans-serif;
    }
    .card {
      width: min(420px, calc(100% - 28px));
      padding: 24px;
      border-radius: 22px;
      background: #fffaf3;
      border: 1px solid #dfd0bb;
      box-shadow: none;
    }
    h1 { margin: 0 0 8px; font-size: 26px; }
    p { color: #6d6359; line-height: 1.7; }
    form { display: grid; gap: 12px; margin-top: 16px; }
    input, button {
      width: 100%;
      padding: 12px 14px;
      border-radius: 12px;
      font-size: 15px;
      box-sizing: border-box;
    }
    input { border: 1px solid #dfd0bb; background: white; }
    button {
      border: 0;
      color: white;
      font-weight: 700;
      background: #8b4a27;
    }
    .hint {
      margin-top: 14px;
      padding: 12px;
      border-radius: 12px;
      background: #f1e3cf;
      color: #7b4f2b;
      line-height: 1.7;
    }
  </style>
</head>
<body>
  <main class="card">
    <h1>四诊报告</h1>
    <p>患者用终端填写手机号并完成检测后，可在这里登录查看本次报告和历史记录。</p>
    <form method="post" action="/mobile/send-code">
      <input name="phone" value="{{ phone or '' }}" placeholder="手机号">
      <button type="submit">获取验证码</button>
    </form>
    <form method="post" action="/mobile/login">
      <input name="phone" value="{{ phone or '' }}" placeholder="手机号">
      <input name="code" placeholder="验证码">
      <button type="submit">登录查看报告</button>
    </form>
    {% if dev_code %}
    <div class="hint">本地演示验证码：<strong>{{ dev_code }}</strong></div>
    {% endif %}
    {% if error %}
    <div class="hint">{{ error }}</div>
    {% endif %}
  </main>
  <script>
    if ("serviceWorker" in navigator) {
      navigator.serviceWorker.register("/mobile/sw.js").catch(function () {});
    }
  </script>
</body>
</html>
"""


MOBILE_RECORDS_TEMPLATE = """
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="theme-color" content="#8b4a27">
  <link rel="manifest" href="/mobile/manifest.json">
  <title>历史四诊记录</title>
  <style>
    body {
      margin: 0;
      background: #f6f0e7;
      color: #2f271f;
      font-family: "Microsoft YaHei", "PingFang SC", sans-serif;
    }
    .wrap { width: min(780px, calc(100% - 28px)); margin: 22px auto 40px; }
    .hero, .record {
      border: 1px solid #dfd0bb;
      border-radius: 18px;
      background: #fffaf3;
      box-shadow: none;
    }
    .hero { padding: 20px; margin-bottom: 14px; }
    h1 { margin: 0 0 8px; font-size: 26px; }
    .muted { color: #6d6359; line-height: 1.7; }
    .tip {
      margin-top: 12px;
      padding: 12px;
      border-radius: 14px;
      background: #f1e3cf;
      color: #7b4f2b;
      line-height: 1.7;
    }
    .record { padding: 16px; margin-top: 12px; }
    a { color: #8b4a27; text-decoration: none; font-weight: 700; }
    .latest {
      margin-top: 14px;
      padding: 16px;
      border-radius: 16px;
      background: #8b4a27;
      color: white;
    }
    .latest a { color: white; }
    .latest .muted { color: rgba(255,255,255,0.82); }
    .empty {
      padding: 18px;
      border-radius: 16px;
      border: 1px dashed #dfd0bb;
      color: #6d6359;
      background: #fffaf3;
    }
  </style>
</head>
<body>
  <div class="wrap">
    <section class="hero">
      <h1>历史四诊记录</h1>
      <div class="muted">手机号：{{ phone }}，共 {{ records|length }} 条记录。终端上传完成后，记录会自动出现在这里。</div>
      <div class="tip">手机浏览器打开本页后，可以选择“添加到主屏幕”，之后就像 App 一样进入。</div>
    </section>
    {% if records %}
      {% set latest = records[0] %}
      <article class="latest">
        <strong>最新报告</strong>
        <h2><a href="/mobile/report/{{ latest.record_id }}">{{ latest.last_summary.main_tendency }}</a></h2>
        <div class="muted">
          时间：{{ latest.last_summary.time }}<br>
          报告编号：{{ latest.record_id }}
        </div>
      </article>
      {% for record in records %}
      <article class="record">
        <a href="/mobile/report/{{ record.record_id }}">{{ record.record_id }}</a>
        <div class="muted">
          时间：{{ record.last_summary.time }}<br>
          综合倾向：{{ record.last_summary.main_tendency }}<br>
          分享链接：<a href="{{ record.qrcode_url }}">{{ record.qrcode_url }}</a>
        </div>
      </article>
      {% endfor %}
    {% else %}
      <div class="empty">还没有该手机号的四诊记录。板端上传后会自动出现在这里。</div>
    {% endif %}
  </div>
  <script>
    if ("serviceWorker" in navigator) {
      navigator.serviceWorker.register("/mobile/sw.js").catch(function () {});
    }
  </script>
</body>
</html>
"""


PORTAL_TEMPLATE = """
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>中医四诊云端</title>
  <style>
    body { margin: 0; min-height: 100vh; display: grid; place-items: center; background: #f7f3ed; color: #2f271f; font-family: "Microsoft YaHei", "PingFang SC", sans-serif; }
    .wrap { width: min(520px, calc(100% - 28px)); padding: 24px; border: 1px solid #dfd0bb; border-radius: 16px; background: #fffaf3; }
    h1 { margin: 0 0 10px; font-size: 26px; }
    p { margin: 0 0 18px; color: #6d6359; line-height: 1.7; }
    a { display: block; margin-top: 12px; padding: 13px 14px; border-radius: 10px; background: #8b4a27; color: #fff; text-decoration: none; text-align: center; font-weight: 700; }
    a.secondary { background: #ede4d8; color: #2f271f; }
  </style>
</head>
<body>
  <main class="wrap">
    <h1>中医四诊云端</h1>
    <p>本地云端负责接收终端上传记录、自动建档、保存历史报告，并提供手机端查看入口。</p>
    <a href="/mobile">手机端登录</a>
    <a class="secondary" href="/backend">后端管理</a>
  </main>
</body>
</html>
"""


BACKEND_TEMPLATE = """
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>后端管理</title>
  <style>
    :root { --bg:#f6f0e7; --panel:#fffaf3; --line:#dfd0bb; --ink:#2f271f; --muted:#6d6359; --accent:#8b4a27; }
    * { box-sizing: border-box; }
    body { margin: 0; background: var(--bg); color: var(--ink); font-family: "Microsoft YaHei", "PingFang SC", sans-serif; }
    .wrap { width: min(1080px, calc(100% - 28px)); margin: 22px auto 40px; }
    .hero, .card, .table { background: var(--panel); border: 1px solid var(--line); border-radius: 16px; }
    .hero { padding: 22px; margin-bottom: 16px; display: flex; justify-content: space-between; gap: 18px; align-items: flex-start; }
    h1 { margin: 0 0 8px; font-size: 28px; }
    h2 { margin: 0 0 12px; font-size: 18px; }
    .muted { color: var(--muted); line-height: 1.7; }
    .grid { display: grid; grid-template-columns: repeat(3, 1fr); gap: 14px; margin-bottom: 14px; }
    .card { padding: 18px; }
    .metric { font-size: 32px; font-weight: 800; color: var(--accent); }
    .main { display: grid; grid-template-columns: 1fr 300px; gap: 14px; align-items: start; }
    .table { padding: 16px; overflow: auto; }
    table { width: 100%; border-collapse: collapse; min-width: 640px; }
    th, td { padding: 10px 8px; border-bottom: 1px solid #eadfce; text-align: left; font-size: 14px; }
    th { color: var(--muted); font-weight: 700; }
    a { color: var(--accent); text-decoration: none; font-weight: 700; }
    .qr { text-align: center; }
    .qr img { width: 210px; height: 210px; background: #fff; border: 1px solid var(--line); border-radius: 10px; padding: 10px; }
    .path { word-break: break-all; font-family: Consolas, monospace; font-size: 13px; }
    @media (max-width: 860px) { .hero, .main { display: block; } .grid { grid-template-columns: 1fr; } .qr { margin-top: 14px; } }
  </style>
</head>
<body>
  <main class="wrap">
    <section class="hero">
      <div>
        <h1>后端管理</h1>
        <div class="muted">用于查看本地数据库状态、最近上传记录和手机端登录入口。终端继续通过 <strong>POST /api/upload-record</strong> 上传。</div>
      </div>
      <div class="muted">服务地址：<a href="{{ base_url }}">{{ base_url }}</a></div>
    </section>

    <section class="grid">
      <div class="card"><div class="muted">用户档案数量</div><div class="metric">{{ patient_count }}</div></div>
      <div class="card"><div class="muted">四诊记录数量</div><div class="metric">{{ record_count }}</div></div>
      <div class="card"><div class="muted">数据库文件</div><div class="path">{{ db_file }}</div></div>
    </section>

    <section class="table" style="margin-bottom:14px;">
      <h2>用户档案</h2>
      {% if users %}
      <table>
        <thead><tr><th>手机号</th><th>性别</th><th>年龄</th><th>记录数</th><th>最近上传</th><th>最新倾向</th></tr></thead>
        <tbody>
        {% for user in users %}
          <tr>
            <td><a href="/backend/users/{{ user.phone }}">{{ user.phone_masked }}</a></td>
            <td>{{ user.gender }}</td>
            <td>{{ user.age }}</td>
            <td>{{ user.record_count }}</td>
            <td>{{ user.last_seen }}</td>
            <td>{{ user.latest_summary.main_tendency }}</td>
          </tr>
        {% endfor %}
        </tbody>
      </table>
      {% else %}
      <div class="muted">还没有用户档案。</div>
      {% endif %}
    </section>

    <section class="main">
      <div class="table">
        <h2>最近上传记录</h2>
        {% if recent_records %}
        <table>
          <thead><tr><th>时间</th><th>手机号</th><th>综合倾向</th><th>报告编号</th></tr></thead>
          <tbody>
          {% for record in recent_records %}
            <tr>
              <td>{{ record.last_summary.time }}</td>
              <td>{{ record.phone_masked }}</td>
              <td>{{ record.last_summary.main_tendency }}</td>
              <td><a href="/backend/reports/{{ record.record_id }}">{{ record.record_id }}</a></td>
            </tr>
          {% endfor %}
          </tbody>
        </table>
        {% else %}
        <div class="muted">还没有收到终端上传记录。</div>
        {% endif %}
      </div>
      <aside class="card qr">
        <h2>手机端登录二维码</h2>
        <img src="/backend/mobile-login-qr.svg" alt="手机端登录二维码">
        <div class="muted">终端“扫码获取”区域使用这个入口。扫码后仍需手机号验证码登录。</div>
        <p><a href="{{ mobile_url }}">{{ mobile_url }}</a></p>
      </aside>
    </section>
  </main>
</body>
</html>
"""


BACKEND_USER_TEMPLATE = """
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>用户记录</title>
  <style>
    :root { --bg:#f6f0e7; --panel:#fffaf3; --line:#dfd0bb; --ink:#2f271f; --muted:#6d6359; --accent:#8b4a27; }
    * { box-sizing: border-box; }
    body { margin: 0; background: var(--bg); color: var(--ink); font-family: "Microsoft YaHei", "PingFang SC", sans-serif; }
    .wrap { width: min(980px, calc(100% - 28px)); margin: 22px auto 40px; }
    .hero, .table { background: var(--panel); border: 1px solid var(--line); border-radius: 16px; padding: 18px; margin-bottom: 14px; }
    h1 { margin: 0 0 8px; font-size: 26px; }
    .muted { color: var(--muted); line-height: 1.7; }
    table { width: 100%; border-collapse: collapse; min-width: 720px; }
    th, td { padding: 10px 8px; border-bottom: 1px solid #eadfce; text-align: left; font-size: 14px; }
    th { color: var(--muted); }
    a { color: var(--accent); text-decoration: none; font-weight: 700; }
    .table { overflow:auto; }
  </style>
</head>
<body>
  <main class="wrap">
    <section class="hero">
      <a href="/backend">返回后端管理</a>
      <h1>用户记录</h1>
      <div class="muted">
        手机号：{{ user.phone_masked }}<br>
        性别/年龄：{{ user.gender }} / {{ user.age }}<br>
        首次建档：{{ user.first_seen }}<br>
        最近上传：{{ user.last_seen }}
      </div>
    </section>
    <section class="table">
      <h2>四诊记录</h2>
      {% if records %}
      <table>
        <thead><tr><th>时间</th><th>综合倾向</th><th>报告编号</th><th>设备</th></tr></thead>
        <tbody>
        {% for record in records %}
        <tr>
          <td>{{ record.last_summary.time }}</td>
          <td>{{ record.last_summary.main_tendency }}</td>
          <td><a href="/backend/reports/{{ record.record_id }}">{{ record.record_id }}</a></td>
          <td>{{ record.device_id }}</td>
        </tr>
        {% endfor %}
        </tbody>
      </table>
      {% else %}
      <div class="muted">该用户还没有四诊记录。</div>
      {% endif %}
    </section>
  </main>
</body>
</html>
"""


REPORT_TEMPLATE = """
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="theme-color" content="#8b4a27">
  <title>四诊报告</title>
  <style>
    :root { --bg:#f6f0e7; --panel:#fffaf3; --line:#dfd0bb; --ink:#2f271f; --muted:#6d6359; --accent:#8b4a27; }
    * { box-sizing: border-box; }
    body { margin: 0; background: var(--bg); color: var(--ink); font-family: "Microsoft YaHei", "PingFang SC", sans-serif; }
    .wrap { width: min(820px, calc(100% - 28px)); margin: 22px auto 40px; }
    .hero, .card { background: var(--panel); border: 1px solid var(--line); border-radius: 16px; padding: 18px; margin-bottom: 14px; }
    h1 { margin: 0 0 8px; font-size: 26px; }
    h2 { margin: 0 0 10px; font-size: 18px; color: var(--accent); }
    .muted { color: var(--muted); line-height: 1.7; }
    .summary { padding: 16px; border-radius: 14px; background: #8b4a27; color: #fff; margin-top: 12px; }
    .summary h2 { color: #fff; }
    .grid { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; }
    .item { padding: 12px; border-radius: 12px; background: #fff; border: 1px solid #eadfce; line-height: 1.7; }
    ul { margin: 8px 0 0; padding-left: 18px; line-height: 1.8; }
    a { color: var(--accent); text-decoration: none; font-weight: 700; }
    .actions { display: flex; gap: 10px; flex-wrap: wrap; margin-top: 12px; }
    .button { display: inline-block; padding: 10px 12px; border-radius: 10px; background: var(--accent); color: #fff; }
    .button.secondary { background: #ede4d8; color: var(--ink); }
    @media (max-width: 640px) { .grid { grid-template-columns: 1fr; } }
  </style>
</head>
<body>
  <main class="wrap">
    <section class="hero">
      <h1>四诊报告</h1>
      <div class="muted">
        手机号：{{ phone_masked }}<br>
        报告编号：{{ report.record_id }}<br>
        时间：{{ report.last_summary.time }}
      </div>
      <div class="actions">
        <a class="button secondary" href="/mobile/records">返回档案</a>
        <a class="button secondary" href="/mobile/logout">切换账号</a>
      </div>
      <div class="summary">
        <h2>本次综合倾向</h2>
        <strong>{{ report.last_summary.main_tendency }}</strong>
      </div>
    </section>

    <section class="card">
      <h2>四诊摘要</h2>
      <div class="grid">
        <div class="item"><strong>望诊</strong><br>{{ detail.wangzhen }}</div>
        <div class="item"><strong>闻诊</strong><br>{{ detail.wenzhen_audio }}</div>
        <div class="item"><strong>问诊</strong><br>{{ detail.wenzhen_question }}</div>
        <div class="item"><strong>切诊</strong><br>{{ detail.qiezhen }}</div>
      </div>
    </section>

    <section class="card">
      <h2>核心差异</h2>
      {% if report["compare_summary"]["items"] %}
      <ul>
        {% for item in report["compare_summary"]["items"] %}
        <li>{{ item }}</li>
        {% endfor %}
      </ul>
      {% else %}
      <div class="muted">首次记录，已建立基线。</div>
      {% endif %}
      {% if report["compare_summary"]["advice_recommended"] %}
      <div class="actions"><a class="button" href="/mobile/advice">查看调理建议</a></div>
      {% endif %}
    </section>
  </main>
</body>
</html>
"""


MOBILE_LOGIN_TEMPLATE = """
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="theme-color" content="#8b4a27">
  <link rel="manifest" href="/mobile/manifest.json">
  <title>四诊报告登录</title>
  <style>
    body { margin: 0; min-height: 100vh; display: grid; place-items: center; background: #f7f3ed; color: #2f271f; font-family: "Microsoft YaHei", "PingFang SC", sans-serif; }
    .card { width: min(430px, calc(100% - 28px)); padding: 24px; border-radius: 18px; background: #fffaf3; border: 1px solid #dfd0bb; }
    h1 { margin: 0 0 8px; font-size: 26px; }
    p { color: #6d6359; line-height: 1.7; }
    form { display: grid; gap: 12px; margin-top: 16px; }
    input, button, .button { width: 100%; padding: 12px 14px; border-radius: 12px; font-size: 15px; box-sizing: border-box; }
    input { border: 1px solid #dfd0bb; background: white; }
    button, .button { border: 0; color: white; font-weight: 700; background: #8b4a27; text-align: center; text-decoration: none; display: block; }
    .secondary { background: #ede4d8; color: #2f271f; margin-top: 10px; }
    .hint { margin-top: 14px; padding: 12px; border-radius: 12px; background: #f1e3cf; color: #7b4f2b; line-height: 1.7; }
  </style>
</head>
<body>
  <main class="card">
    <h1>四诊报告</h1>
    {% if active_phone %}
      <p>当前已登录：{{ phone_masked }}</p>
      <a class="button" href="/mobile/records">进入我的档案</a>
      <a class="button secondary" href="/mobile/logout">切换账号</a>
    {% else %}
      <p>请输入终端建档时填写的手机号，验证后查看自己的历史报告。</p>
      <form method="post" action="/mobile/send-code">
        <input name="phone" value="{{ phone or '' }}" placeholder="手机号">
        <button type="submit">获取验证码</button>
      </form>
      <form method="post" action="/mobile/login">
        <input type="hidden" name="phone" value="{{ phone or '' }}">
        <input name="code" placeholder="验证码">
        <button type="submit">登录查看报告</button>
      </form>
      {% if dev_code %}
      <div class="hint">本地演示验证码：<strong>{{ dev_code }}</strong></div>
      {% endif %}
      {% if error %}
      <div class="hint">{{ error }}</div>
      {% endif %}
    {% endif %}
  </main>
  <script>
    if ("serviceWorker" in navigator) {
      navigator.serviceWorker.register("/mobile/sw.js").catch(function () {});
    }
  </script>
</body>
</html>
"""


MOBILE_RECORDS_TEMPLATE = """
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="theme-color" content="#8b4a27">
  <link rel="manifest" href="/mobile/manifest.json">
  <title>我的四诊档案</title>
  <style>
    body { margin: 0; background: #f6f0e7; color: #2f271f; font-family: "Microsoft YaHei", "PingFang SC", sans-serif; }
    .wrap { width: min(780px, calc(100% - 28px)); margin: 22px auto 40px; }
    .hero, .record, .latest { border: 1px solid #dfd0bb; border-radius: 16px; background: #fffaf3; padding: 18px; margin-bottom: 14px; }
    h1 { margin: 0 0 8px; font-size: 26px; }
    h2 { margin: 0 0 8px; font-size: 20px; }
    .muted { color: #6d6359; line-height: 1.7; }
    .actions { display: flex; gap: 10px; flex-wrap: wrap; margin-top: 12px; }
    a { color: #8b4a27; text-decoration: none; font-weight: 700; }
    .button { display: inline-block; padding: 10px 12px; border-radius: 10px; background: #8b4a27; color: #fff; }
    .button.secondary { background: #ede4d8; color: #2f271f; }
    .latest { background: #8b4a27; color: white; }
    .latest a { color: white; }
    .latest .muted { color: rgba(255,255,255,0.84); }
    .empty { padding: 18px; border-radius: 16px; border: 1px dashed #dfd0bb; color: #6d6359; background: #fffaf3; }
  </style>
</head>
<body>
  <div class="wrap">
    <section class="hero">
      <h1>我的四诊档案</h1>
      <div class="muted">手机号：{{ phone_masked }}，共 {{ records|length }} 条记录。终端上传完成后，记录会自动出现在这里。</div>
      <div class="actions">
        <a class="button secondary" href="/mobile">返回登录入口</a>
        <a class="button secondary" href="/mobile/logout">切换账号</a>
      </div>
    </section>
    {% if records %}
      {% set latest = records[0] %}
      <article class="latest">
        <strong>最新报告</strong>
        <h2><a href="/mobile/report/{{ latest.record_id }}">{{ latest.last_summary.main_tendency }}</a></h2>
        <div class="muted">
          时间：{{ latest.last_summary.time }}<br>
          报告编号：{{ latest.record_id }}
        </div>
      </article>
      {% for record in records %}
      <article class="record">
        <a href="/mobile/report/{{ record.record_id }}">{{ record.record_id }}</a>
        <div class="muted">
          时间：{{ record.last_summary.time }}<br>
          综合倾向：{{ record.last_summary.main_tendency }}
        </div>
      </article>
      {% endfor %}
    {% else %}
      <div class="empty">还没有该手机号的四诊记录。终端上传后会自动出现在这里。</div>
    {% endif %}
  </div>
  <script>
    if ("serviceWorker" in navigator) {
      navigator.serviceWorker.register("/mobile/sw.js").catch(function () {});
    }
  </script>
</body>
</html>
"""


def ensure_storage() -> None:
    DATA_DIR.mkdir(parents=True, exist_ok=True)
    if not REPORTS_FILE.exists():
        REPORTS_FILE.write_text("{}", encoding="utf-8")
    if not PATIENTS_FILE.exists():
        PATIENTS_FILE.write_text("{}", encoding="utf-8")
    if not PENDING_RECORD_FILE.exists():
        save_pending_record(default_pending_record())
    if not RUNTIME_STATE_FILE.exists():
        save_runtime_state(default_runtime_state())
    init_database()


def load_reports() -> dict[str, Any]:
    ensure_storage()
    try:
        data = json.loads(REPORTS_FILE.read_text(encoding="utf-8"))
        return data if isinstance(data, dict) else {}
    except json.JSONDecodeError:
        return {}


def save_reports(reports: dict[str, Any]) -> None:
    ensure_storage()
    REPORTS_FILE.write_text(
        json.dumps(reports, ensure_ascii=False, indent=2),
        encoding="utf-8",
    )


def load_patients() -> dict[str, Any]:
    ensure_storage()
    try:
        data = json.loads(PATIENTS_FILE.read_text(encoding="utf-8"))
        return data if isinstance(data, dict) else {}
    except json.JSONDecodeError:
        return {}


def save_patients(patients: dict[str, Any]) -> None:
    ensure_storage()
    PATIENTS_FILE.write_text(
        json.dumps(patients, ensure_ascii=False, indent=2),
        encoding="utf-8",
    )


def db_connect() -> sqlite3.Connection:
    DATA_DIR.mkdir(parents=True, exist_ok=True)
    conn = sqlite3.connect(DB_FILE)
    conn.row_factory = sqlite3.Row
    return conn


def init_database() -> None:
    with db_connect() as conn:
        conn.executescript(
            """
            CREATE TABLE IF NOT EXISTS patients (
                phone TEXT PRIMARY KEY,
                user_id TEXT NOT NULL,
                gender TEXT,
                age INTEGER,
                device_id TEXT,
                first_seen TEXT NOT NULL,
                last_seen TEXT NOT NULL,
                latest_record_id TEXT,
                latest_summary_json TEXT NOT NULL DEFAULT '{}'
            );

            CREATE TABLE IF NOT EXISTS records (
                record_id TEXT PRIMARY KEY,
                phone TEXT NOT NULL,
                user_id TEXT NOT NULL,
                device_id TEXT,
                gender TEXT,
                age INTEGER,
                payload_json TEXT NOT NULL,
                report_json TEXT NOT NULL,
                last_summary_json TEXT NOT NULL,
                compare_summary_json TEXT NOT NULL,
                qrcode_token TEXT NOT NULL UNIQUE,
                qrcode_url TEXT NOT NULL,
                upload_remote TEXT,
                created_at INTEGER NOT NULL,
                FOREIGN KEY(phone) REFERENCES patients(phone)
            );

            CREATE TABLE IF NOT EXISTS verification_codes (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                phone TEXT NOT NULL,
                code TEXT NOT NULL,
                expires_at INTEGER NOT NULL,
                used INTEGER NOT NULL DEFAULT 0,
                created_at INTEGER NOT NULL
            );

            CREATE TABLE IF NOT EXISTS qr_tokens (
                token TEXT PRIMARY KEY,
                record_id TEXT NOT NULL,
                phone TEXT NOT NULL,
                expires_at INTEGER,
                created_at INTEGER NOT NULL,
                FOREIGN KEY(record_id) REFERENCES records(record_id)
            );

            CREATE TABLE IF NOT EXISTS sessions (
                token TEXT PRIMARY KEY,
                phone TEXT NOT NULL,
                expires_at INTEGER NOT NULL,
                created_at INTEGER NOT NULL
            );
            """
        )


def build_qrcode_token() -> str:
    return secrets.token_urlsafe(12)


def build_mobile_session_token() -> str:
    return secrets.token_urlsafe(24)


def upsert_patient_db(patient: dict[str, Any]) -> None:
    init_database()
    with db_connect() as conn:
        conn.execute(
            """
            INSERT INTO patients (
                phone, user_id, gender, age, device_id, first_seen, last_seen,
                latest_record_id, latest_summary_json
            )
            VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)
            ON CONFLICT(phone) DO UPDATE SET
                user_id = excluded.user_id,
                gender = excluded.gender,
                age = excluded.age,
                device_id = excluded.device_id,
                last_seen = excluded.last_seen,
                latest_record_id = excluded.latest_record_id,
                latest_summary_json = excluded.latest_summary_json
            """,
            (
                patient.get("phone", ""),
                patient.get("user_id", ""),
                patient.get("gender", ""),
                patient.get("age"),
                patient.get("device_id", ""),
                patient.get("first_seen", now_text()),
                patient.get("last_seen", now_text()),
                patient.get("latest_record_id", ""),
                json.dumps(patient.get("latest_summary", {}), ensure_ascii=False),
            ),
        )


def save_record_db(report: dict[str, Any], qrcode_token: str) -> None:
    init_database()
    with db_connect() as conn:
        conn.execute(
            """
            INSERT OR REPLACE INTO records (
                record_id, phone, user_id, device_id, gender, age, payload_json,
                report_json, last_summary_json, compare_summary_json,
                qrcode_token, qrcode_url, upload_remote, created_at
            )
            VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
            """,
            (
                report.get("record_id", ""),
                report.get("phone", ""),
                report.get("user_id", ""),
                report.get("device_id", ""),
                report.get("gender", ""),
                report.get("age"),
                json.dumps(report.get("request_payload", {}), ensure_ascii=False),
                json.dumps(report, ensure_ascii=False),
                json.dumps(report.get("last_summary", {}), ensure_ascii=False),
                json.dumps(report.get("compare_summary", {}), ensure_ascii=False),
                qrcode_token,
                report.get("qrcode_url", ""),
                report.get("upload_remote", ""),
                int(report.get("created_at", int(time.time()))),
            ),
        )
        conn.execute(
            """
            INSERT OR REPLACE INTO qr_tokens (token, record_id, phone, expires_at, created_at)
            VALUES (?, ?, ?, ?, ?)
            """,
            (
                qrcode_token,
                report.get("record_id", ""),
                report.get("phone", ""),
                None,
                int(report.get("created_at", int(time.time()))),
            ),
        )


def row_to_record(row: sqlite3.Row) -> dict[str, Any]:
    report = json.loads(row["report_json"])
    report["qrcode_token"] = row["qrcode_token"]
    return sanitize_report_for_display(report)


def get_patient_records_db(phone: str) -> list[dict[str, Any]]:
    init_database()
    with db_connect() as conn:
        rows = conn.execute(
            "SELECT * FROM records WHERE phone = ? ORDER BY created_at DESC",
            (phone,),
        ).fetchall()
    return [row_to_record(row) for row in rows]


def get_record_by_id_db(record_id: str) -> dict[str, Any] | None:
    init_database()
    with db_connect() as conn:
        row = conn.execute(
            "SELECT * FROM records WHERE record_id = ?",
            (record_id,),
        ).fetchone()
    return row_to_record(row) if row else None


def get_record_by_token_db(token: str) -> dict[str, Any] | None:
    init_database()
    with db_connect() as conn:
        row = conn.execute(
            """
            SELECT records.* FROM records
            JOIN qr_tokens ON qr_tokens.record_id = records.record_id
            WHERE qr_tokens.token = ?
            """,
            (token,),
        ).fetchone()
    return row_to_record(row) if row else None


def issue_verification_code(phone: str) -> str:
    init_database()
    code = f"{secrets.randbelow(1000000):06d}"
    now = int(time.time())
    with db_connect() as conn:
        conn.execute(
            """
            INSERT INTO verification_codes (phone, code, expires_at, used, created_at)
            VALUES (?, ?, ?, 0, ?)
            """,
            (phone, code, now + 300, now),
        )
    return code


def verify_code(phone: str, code: str) -> bool:
    init_database()
    now = int(time.time())
    with db_connect() as conn:
        row = conn.execute(
            """
            SELECT id FROM verification_codes
            WHERE phone = ? AND code = ? AND used = 0 AND expires_at >= ?
            ORDER BY created_at DESC LIMIT 1
            """,
            (phone, code, now),
        ).fetchone()
        if not row:
            return False
        conn.execute("UPDATE verification_codes SET used = 1 WHERE id = ?", (row["id"],))
    return True


def create_mobile_session(phone: str) -> str:
    init_database()
    token = build_mobile_session_token()
    now = int(time.time())
    with db_connect() as conn:
        conn.execute(
            "INSERT INTO sessions (token, phone, expires_at, created_at) VALUES (?, ?, ?, ?)",
            (token, phone, now + 86400 * 30, now),
        )
    return token


def phone_by_session_token(token: str) -> str | None:
    if not token:
        return None
    init_database()
    with db_connect() as conn:
        row = conn.execute(
            "SELECT phone FROM sessions WHERE token = ? AND expires_at >= ?",
            (token, int(time.time())),
        ).fetchone()
    return str(row["phone"]) if row else None


def phone_from_session() -> str:
    token = request.headers.get("X-Session-Token", "").strip()
    if not token:
        abort(401, description="X-Session-Token required")
    phone = phone_by_session_token(token)
    if not phone:
        abort(401, description="invalid session")
    return phone


def phone_from_mobile_cookie() -> str | None:
    token = request.cookies.get("mobile_session", "").strip()
    return phone_by_session_token(token)


def default_runtime_state() -> dict[str, Any]:
    return {
        "fetch_count": 0,
        "last_fetch_time": "",
        "last_fetch_remote": "",
    }


def load_runtime_state() -> dict[str, Any]:
    ensure_storage()
    try:
        data = json.loads(RUNTIME_STATE_FILE.read_text(encoding="utf-8"))
        return data if isinstance(data, dict) else default_runtime_state()
    except json.JSONDecodeError:
        return default_runtime_state()


def save_runtime_state(data: dict[str, Any]) -> None:
    DATA_DIR.mkdir(parents=True, exist_ok=True)
    RUNTIME_STATE_FILE.write_text(
        json.dumps(data, ensure_ascii=False, indent=2),
        encoding="utf-8",
    )


def default_pending_record() -> dict[str, Any]:
    return {
        "cmd": "upload_record",
        "device_id": "RA8P1-001",
        "phone": "13800138000",
        "gender": "male",
        "age": 35,
        "record": {
            "wangzhen": {},
            "wenzhen_audio": {},
            "wenzhen_question": {
                "sleep": "poor",
                "fatigue": "often",
            },
            "qiezhen": {},
            "summary": {
                "main_tendency": "气虚倾向",
            },
        },
    }


def load_pending_record() -> dict[str, Any]:
    ensure_storage()
    try:
        data = json.loads(PENDING_RECORD_FILE.read_text(encoding="utf-8"))
        return data if isinstance(data, dict) else default_pending_record()
    except json.JSONDecodeError:
        return default_pending_record()


def save_pending_record(payload: dict[str, Any]) -> None:
    DATA_DIR.mkdir(parents=True, exist_ok=True)
    PENDING_RECORD_FILE.write_text(
        json.dumps(payload, ensure_ascii=False, indent=2),
        encoding="utf-8",
    )


def pending_form_data(payload: dict[str, Any]) -> dict[str, Any]:
    question = payload.get("record", {}).get("wenzhen_question", {})
    summary = payload.get("record", {}).get("summary", {})
    return {
        "device_id": payload.get("device_id", ""),
        "phone": payload.get("phone", ""),
        "gender": payload.get("gender", "male"),
        "age": payload.get("age", ""),
        "sleep": question.get("sleep", ""),
        "fatigue": question.get("fatigue", ""),
        "main_tendency": summary.get("main_tendency", ""),
    }


def build_pending_record_from_form(form: Any) -> dict[str, Any]:
    age_text = str(form.get("age", "")).strip()
    age = int(age_text) if age_text.isdigit() else 0
    return {
        "cmd": "upload_record",
        "device_id": str(form.get("device_id", "")).strip(),
        "phone": str(form.get("phone", "")).strip(),
        "gender": str(form.get("gender", "male")).strip() or "male",
        "age": age,
        "record": {
            "wangzhen": {},
            "wenzhen_audio": {},
            "wenzhen_question": {
                "sleep": str(form.get("sleep", "")).strip(),
                "fatigue": str(form.get("fatigue", "")).strip(),
            },
            "qiezhen": {},
            "summary": {
                "main_tendency": str(form.get("main_tendency", "")).strip(),
            },
        },
    }


def compact_json(data: dict[str, Any]) -> str:
    return json.dumps(data, ensure_ascii=False, separators=(",", ":"))


def mobile_login_url() -> str:
    return f"{BASE_URL}/mobile"


def build_qrcode_url(record_id: str) -> str:
    return mobile_login_url()


def build_user_id(phone: str) -> str:
    digits = "".join(ch for ch in phone if ch.isdigit())
    suffix = digits[-4:] if digits else "0001"
    return f"u_{suffix}"


def build_record_id() -> str:
    return f"r_{int(time.time() * 1000)}"


def now_text() -> str:
    return time.strftime("%Y-%m-%d %H:%M:%S", time.localtime())


def mask_phone(phone: str) -> str:
    digits = "".join(ch for ch in phone if ch.isdigit())
    if len(digits) >= 11:
        return f"{digits[:3]}****{digits[-4:]}"
    if len(digits) >= 7:
        return f"{digits[:3]}****{digits[-2:]}"
    return phone


def clean_display_text(value: Any, fallback: str = "未识别") -> str:
    text = str(value or "").strip()
    if not text:
        return fallback
    if set(text) <= {"?"} or "??" in text:
        return fallback
    return text


def sanitize_report_for_display(report: dict[str, Any]) -> dict[str, Any]:
    last_summary = report.get("last_summary", {})
    if isinstance(last_summary, dict):
        last_summary["main_tendency"] = clean_display_text(
            last_summary.get("main_tendency"),
            "未识别",
        )
    compare_summary = report.get("compare_summary", {})
    if isinstance(compare_summary, dict):
        items = compare_summary.get("items", [])
        if isinstance(items, list):
            compare_summary["items"] = [
                clean_display_text(item, "首次记录，已建立基线。后续再次检测后将生成趋势解释。")
                for item in items
            ]
    return report


def compare_summary_brief(report: dict[str, Any]) -> str:
    items = report.get("compare_summary", {}).get("items", [])
    if isinstance(items, list) and items:
        return str(items[-1])
    return str(report.get("last_summary", {}).get("main_tendency", ""))


def api_record_summary(report: dict[str, Any]) -> dict[str, Any]:
    record_id = str(report.get("record_id", ""))
    return {
        "record_id": record_id,
        "created_at": report.get("last_summary", {}).get("time", ""),
        "main_tendency": report.get("last_summary", {}).get("main_tendency", ""),
        "summary_brief": compare_summary_brief(report),
        "report_url": f"/mobile/report/{record_id}",
        "qrcode_url": report.get("qrcode_url", ""),
    }


def api_report_payload(report: dict[str, Any]) -> dict[str, Any]:
    payload = report.get("request_payload", {})
    return {
        "ok": True,
        "record_id": report.get("record_id", ""),
        "user_id": report.get("user_id", ""),
        "device_id": report.get("device_id", ""),
        "created_at": report.get("last_summary", {}).get("time", ""),
        "phone_masked": mask_phone(str(report.get("phone", ""))),
        "gender": report.get("gender", ""),
        "age": report.get("age"),
        "record": payload.get("record", {}) if isinstance(payload, dict) else {},
        "last_summary": report.get("last_summary", {}),
        "compare_summary": report.get("compare_summary", {}),
        "qrcode_url": report.get("qrcode_url", ""),
    }


def build_patient_archive(
    phone: str,
    payload: dict[str, Any],
    reports: dict[str, Any],
) -> dict[str, Any]:
    old_record_ids = [
        record_id
        for record_id, report in sorted(
            reports.items(),
            key=lambda item: item[1].get("created_at", 0),
        )
        if report.get("phone") == phone
    ]
    return {
        "user_id": build_user_id(phone),
        "phone": phone,
        "gender": str(payload.get("gender", "")).strip(),
        "age": payload.get("age"),
        "device_id": str(payload.get("device_id", "")).strip(),
        "first_seen": now_text(),
        "last_seen": now_text(),
        "record_ids": old_record_ids,
        "latest_summary": {},
    }


def get_previous_patient_record(
    patient: dict[str, Any],
    reports: dict[str, Any],
) -> dict[str, Any] | None:
    for record_id in reversed(patient.get("record_ids", [])):
        report = reports.get(record_id)
        if report:
            return report
    return None


def analyze_main_tendency(payload: dict[str, Any]) -> str:
    record = payload.get("record", {})
    if not isinstance(record, dict):
        return "待进一步分析"

    summary = record.get("summary", {})
    if isinstance(summary, dict):
        tendency = summary.get("main_tendency")
        if isinstance(tendency, str) and tendency.strip():
            return tendency.strip()

    question = record.get("wenzhen_question", {})
    if isinstance(question, dict):
        fatigue = str(question.get("fatigue", "")).strip().lower()
        sleep = str(question.get("sleep", "")).strip().lower()
        if fatigue in {"high", "often", "yes"} or sleep in {"poor", "bad"}:
            return "气虚倾向"

    return "基本平稳"


def question_answer_stats(payload: dict[str, Any] | None) -> tuple[int, int, list[Any]]:
    if not isinstance(payload, dict):
        return 0, 0, []

    record = payload.get("record", {})
    if not isinstance(record, dict):
        return 0, 0, []

    question = record.get("wenzhen_question", {})
    if not isinstance(question, dict):
        return 0, 0, []

    answers = question.get("answers", [])
    if not isinstance(answers, list):
        answers = []

    answered = sum(1 for item in answers if item in (1, 2, "1", "2"))
    yes_count = sum(1 for item in answers if item in (2, "2"))
    return answered, yes_count, answers


def pulse_stats(payload: dict[str, Any] | None) -> tuple[int, int]:
    if not isinstance(payload, dict):
        return 0, 0

    record = payload.get("record", {})
    if not isinstance(record, dict):
        return 0, 0

    qiezhen = record.get("qiezhen", {})
    if not isinstance(qiezhen, dict):
        return 0, 0

    try:
        sample_count = int(qiezhen.get("sample_count", 0) or 0)
    except (TypeError, ValueError):
        sample_count = 0
    try:
        average_peak = int(qiezhen.get("average_peak_to_peak", 0) or 0)
    except (TypeError, ValueError):
        average_peak = 0
    return sample_count, average_peak


TENDENCY_ADVICE: dict[str, str] = {
    "基本平稳": "继续保持规律作息、清淡饮食和适度活动，后续以稳定观察为主。",
    "湿热倾向": "近期应少辛辣油腻、少饮酒熬夜，并观察口苦、口气、大便黏滞或小便偏黄等表现。",
    "痰湿/食滞倾向": "建议控制夜宵和甜腻厚味，饭后适度活动，重点观察腹胀、困倦、食欲和大便情况。",
    "寒湿/偏寒倾向": "建议注意保暖，少食生冷寒凉，避免久坐受凉，并观察怕冷、便溏或肢体沉重等表现。",
    "气虚偏虚倾向": "建议避免过劳，保证睡眠和规律进食，关注乏力、自汗、气短和食欲变化。",
    "阴虚虚热倾向": "建议减少熬夜和燥热辛辣，注意补充水分，观察口干、夜汗、睡眠和便干情况。",
    "气滞血瘀倾向": "建议保持情绪舒展和适度活动，关注胸胁胀闷、固定疼痛或舌色偏暗等表现。",
    "表证/外感倾向": "近期注意休息、保暖和补水，观察怕冷、发热、头痛、咽部不适等外感表现。",
    "复合倾向": "本次线索较分散，建议结合综合结论逐项查看，优先处理最明显的不适和生活诱因。",
    "未知": "本次倾向暂不明确，建议补齐四诊信息后再看趋势。",
}


def normalize_tendency_name(value: Any) -> str:
    text = str(value or "").strip()
    if not text:
        return "未知"
    aliases = {
        "平稳": "基本平稳",
        "正常": "基本平稳",
        "暂未形成单一倾向": "基本平稳",
        "暂无明显单一倾向": "基本平稳",
        "暂无明显倾向": "基本平稳",
        "湿热": "湿热倾向",
        "痰湿": "痰湿/食滞倾向",
        "食滞": "痰湿/食滞倾向",
        "寒湿": "寒湿/偏寒倾向",
        "寒湿倾向": "寒湿/偏寒倾向",
        "偏寒": "寒湿/偏寒倾向",
        "气虚": "气虚偏虚倾向",
        "阴虚": "阴虚虚热倾向",
        "血瘀": "气滞血瘀倾向",
        "瘀滞": "气滞血瘀倾向",
        "表证": "表证/外感倾向",
        "外感": "表证/外感倾向",
        "混杂倾向": "复合倾向",
        "复合": "复合倾向",
    }
    return aliases.get(text, text)


def tendency_compare_text(previous_tendency: str, current_tendency: str) -> tuple[str, bool, str]:
    previous = normalize_tendency_name(previous_tendency)
    current = normalize_tendency_name(current_tendency)
    current_advice = TENDENCY_ADVICE.get(current, TENDENCY_ADVICE["未知"])
    current_label = current.replace("倾向", "")

    if previous == current:
        if "基本平稳" == current:
            return "综合倾向较上次保持平稳，当前未见明显单一偏向，可继续维持现有生活节律。", False, ""
        return f"综合倾向仍以{current}为主，本次相关表现仍需继续关注；{current_advice}", True, f"{current}持续存在"

    if "基本平稳" == previous and "基本平稳" != current:
        return f"综合倾向由基本平稳转为{current}，本次更偏向{current_label}表现；{current_advice}", True, f"由平稳转为{current}"

    if "基本平稳" != previous and "基本平稳" == current:
        return f"综合倾向由{previous}转为基本平稳，提示相关偏向线索较前减轻，建议继续保持当前调养方式。", False, ""

    if "复合倾向" in {previous, current}:
        return f"综合倾向由{previous}转为{current}，本次表现不再集中于单一方向；建议结合综合结论和调养科普继续观察。", True, "复合倾向或倾向变化"

    return f"综合倾向由{previous}转为{current}，本次更偏向{current_label}表现；{current_advice}", True, f"主要倾向转为{current}"


TONGUE_COLOR_COMPARE: dict[tuple[str, str], str] = {
    ("白苔", "白苔"): "苔色较上次稳定，热象线索不明显，需结合整体结果继续观察。",
    ("白苔", "淡黄苔"): "苔色由白苔转为淡黄苔，提示热象线索轻度增加，近期应少辛辣油腻、少熬夜。",
    ("白苔", "黄苔"): "苔色由白苔转为黄苔，提示热象或湿热线索较前增强，应重点注意饮食积滞、口苦口气和大便黏滞等情况。",
    ("淡黄苔", "白苔"): "苔色由淡黄苔转为白苔，提示热象线索较前减轻，整体更趋平和。",
    ("淡黄苔", "淡黄苔"): "苔色仍为淡黄苔，提示轻度热象线索持续，建议继续关注饮食、睡眠和口腔状态。",
    ("淡黄苔", "黄苔"): "苔色由淡黄苔转为黄苔，提示热象线索增强，应减少辛辣油腻、夜宵和熬夜。",
    ("黄苔", "白苔"): "苔色由黄苔转为白苔，提示热象线索明显减轻，本次较前趋于平稳。",
    ("黄苔", "淡黄苔"): "苔色由黄苔转为淡黄苔，提示热象有所减轻，但仍需继续观察口苦、口干和大便情况。",
    ("黄苔", "黄苔"): "苔色仍为黄苔，提示热象或湿热相关线索持续，应继续关注饮食清淡、作息和口气变化。",
}


def tongue_color_compare_text(previous_color: str, current_color: str) -> tuple[str, bool]:
    previous = previous_color if previous_color in TONGUE_TAI_LABELS else "未知"
    current = current_color if current_color in TONGUE_TAI_LABELS else "未知"
    text = TONGUE_COLOR_COMPARE.get((previous, current))
    if text:
        return text, current in {"淡黄苔", "黄苔"} and previous != "黄苔"
    if previous == current:
        return "苔色较上次基本一致，需结合综合倾向继续观察。", False
    return f"苔色由{previous}转为{current}，提示舌象线索发生变化，建议结合综合倾向判断调养重点。", current in {"淡黄苔", "黄苔"}


def detail_part(detail: dict[str, str], index: int) -> str:
    wangzhen = detail.get("wangzhen", "")
    parts = [part.strip() for part in wangzhen.split("、")]
    if 0 <= index < len(parts):
        return parts[index]
    return "未知"


def build_compare_summary(
    previous: dict[str, Any] | None,
    current_payload: dict[str, Any],
    current_tendency: str,
) -> dict[str, Any]:
    if not previous:
        return {
            "title": "核心差异",
            "items": [
                "首次记录，已建立基线",
                "后续再次检测后，系统会结合历史记录生成前后趋势解释。",
            ],
            "advice_recommended": False,
            "advice_reason": "",
        }

    previous_payload = previous.get("request_payload")
    previous_detail = build_terminal_record_detail(previous_payload)
    current_detail = build_terminal_record_detail(current_payload)
    previous_tendency = previous.get("last_summary", {}).get("main_tendency", "未知")
    items: list[str] = []
    advice_recommended = False
    advice_reasons: list[str] = []

    tendency_text, tendency_advice, tendency_reason = tendency_compare_text(previous_tendency, current_tendency)
    items.append(tendency_text)
    if tendency_advice:
        advice_recommended = True
        if tendency_reason:
            advice_reasons.append(tendency_reason)

    previous_color = detail_part(previous_detail, 0)
    current_color = detail_part(current_detail, 0)
    color_text, color_advice = tongue_color_compare_text(previous_color, current_color)
    items.append(color_text)
    if color_advice:
        advice_recommended = True
        advice_reasons.append("苔色热象增强或持续")

    previous_evidence = previous_detail.get("evidence_level", "")
    current_evidence = current_detail.get("evidence_level", "")
    if previous_evidence and current_evidence and previous_evidence != current_evidence:
        items.append(f"证据等级由{previous_evidence}变为{current_evidence}，说明本次支持该判断的四诊线索强度发生变化。")

    previous_coating = detail_part(previous_detail, 2)
    current_coating = detail_part(current_detail, 2)
    if previous_coating != current_coating:
        if "腻苔" == current_coating:
            items.append("苔质转为腻苔，提示痰湿、食滞或湿热相关线索增加，饮食宜清淡并避免过饱。")
            advice_recommended = True
            advice_reasons.append("苔质转腻")
        elif "腻苔" == previous_coating:
            items.append("苔质由腻苔转为不腻，提示痰湿或食滞相关线索较前减轻。")

    previous_audio = previous_detail.get("wenzhen_audio", "")
    current_audio = current_detail.get("wenzhen_audio", "")
    if previous_audio and current_audio and previous_audio != current_audio:
        if "口气偏重" == current_audio:
            items.append("闻诊由未见明显口气转为口气偏重，需关注饮食积滞、湿热和口腔状态。")
            advice_recommended = True
            advice_reasons.append("口气线索增强")
        else:
            items.append("闻诊口气相关线索较前减轻，可继续保持清淡饮食和口腔清洁。")

    previous_sample, previous_peak = pulse_stats(previous_payload)
    current_sample, current_peak = pulse_stats(current_payload)
    if previous_sample or current_sample or previous_peak or current_peak:
        if previous_peak and current_peak:
            peak_delta = current_peak - previous_peak
            if abs(peak_delta) <= 3:
                pass
            elif peak_delta > 0:
                items.append("切诊平均波幅较上次增加，提示本次脉搏波动较前增强，需结合整体倾向观察。")
            else:
                items.append("切诊平均波幅较上次减少，提示本次脉搏波动较前减弱，需结合精神、疲乏和寒热表现观察。")

    if not items:
        items.append("本次与上次整体变化不大，可继续观察并保持规律作息。")

    return {
        "title": "核心差异",
        "items": items[:3],
        "advice_recommended": advice_recommended,
        "advice_reason": "；".join(dict.fromkeys(advice_reasons)),
    }


TONGUE_TAI_LABELS = ["白苔", "淡黄苔", "黄苔"]
TONGUE_ZHI_LABELS = ["暗舌", "淡舌", "正常舌"]
TONGUE_COATING_LABELS = ["腻苔", "不腻", "未知"]
TONGUE_FISSURE_LABELS = ["无裂纹", "有裂纹", "未知"]
TONGUE_TOOTHMARK_LABELS = ["无齿痕", "有齿痕", "未知"]


def label_by_index(labels: list[str], value: Any) -> str:
    try:
        index = int(value)
    except (TypeError, ValueError):
        return "未知"
    if 0 <= index < len(labels):
        return labels[index]
    return "未知"


def build_terminal_record_detail(payload: dict[str, Any] | None) -> dict[str, str]:
    if not isinstance(payload, dict):
        return {}

    record = payload.get("record", {})
    if not isinstance(record, dict):
        record = {}

    summary = record.get("summary", {})
    if not isinstance(summary, dict):
        summary = {}

    wangzhen = record.get("wangzhen", {})
    if not isinstance(wangzhen, dict):
        wangzhen = {}
    tongue_results = wangzhen.get("tongue_results", [])
    if not isinstance(tongue_results, list):
        tongue_results = []
    padded = list(tongue_results[:5]) + [None] * max(0, 5 - len(tongue_results))

    audio = record.get("wenzhen_audio", {})
    if not isinstance(audio, dict):
        audio = {}

    question = record.get("wenzhen_question", {})
    if not isinstance(question, dict):
        question = {}

    qiezhen = record.get("qiezhen", {})
    if not isinstance(qiezhen, dict):
        qiezhen = {}

    return {
        "main_tendency": str(summary.get("main_tendency", "") or ""),
        "evidence_level": str(summary.get("evidence_level", "") or ""),
        "wangzhen": "、".join(
            [
                label_by_index(TONGUE_TAI_LABELS, padded[0]),
                label_by_index(TONGUE_ZHI_LABELS, padded[1]),
                label_by_index(TONGUE_COATING_LABELS, padded[2]),
                label_by_index(TONGUE_FISSURE_LABELS, padded[3]),
                label_by_index(TONGUE_TOOTHMARK_LABELS, padded[4]),
            ]
        ),
        "wenzhen_audio": "口气偏重" if audio.get("bad_breath") else "未见明显口气",
        "wenzhen_question": f"已回答 {question_answer_stats(payload)[0]} 项",
        "qiezhen": f"样本数 {qiezhen.get('sample_count', 0)}，平均波幅 {qiezhen.get('average_peak_to_peak', 0)}",
    }


def validate_upload_payload(data: Any) -> dict[str, Any]:
    if not isinstance(data, dict):
        abort(400, description="JSON body required")

    required_fields = ["cmd", "device_id", "phone", "gender", "age", "record"]
    for field in required_fields:
        if field not in data:
            abort(400, description=f"{field} is required")

    if data.get("cmd") != "upload_record":
        abort(400, description="cmd must be upload_record")

    if not isinstance(data.get("record"), dict):
        abort(400, description="record must be an object")

    return data


def create_upload_result(payload: dict[str, Any]) -> dict[str, Any]:
    reports = load_reports()
    patients = load_patients()
    phone = str(payload.get("phone", "")).strip()

    patient = patients.get(phone)
    if not isinstance(patient, dict):
        patient = build_patient_archive(phone, payload, reports)
    previous = get_previous_patient_record(patient, reports)

    current_tendency = analyze_main_tendency(payload)
    record_id = build_record_id()
    user_id = str(patient.get("user_id") or build_user_id(phone))
    last_summary = {
        "time": now_text(),
        "main_tendency": current_tendency,
    }
    compare_summary = build_compare_summary(previous, payload, current_tendency)
    previous_detail = build_terminal_record_detail(previous.get("request_payload") if previous else None)
    qrcode_token = build_qrcode_token()
    qrcode_url = build_qrcode_url(record_id)

    result = {
        "cmd": "upload_record_result",
        "ok": True,
        "user_id": user_id,
        "record_id": record_id,
        "last_summary": last_summary,
        "compare_summary": compare_summary,
        "previous_main_tendency": previous_detail.get("main_tendency", ""),
        "previous_evidence_level": previous_detail.get("evidence_level", ""),
        "previous_wangzhen": previous_detail.get("wangzhen", ""),
        "previous_wenzhen_audio": previous_detail.get("wenzhen_audio", ""),
        "previous_wenzhen_question": previous_detail.get("wenzhen_question", ""),
        "previous_qiezhen": previous_detail.get("qiezhen", ""),
        "qrcode_url": qrcode_url,
        "qrcode_token": qrcode_token,
    }

    report = {
        "record_id": record_id,
        "user_id": user_id,
        "device_id": str(payload.get("device_id", "")).strip(),
        "phone": phone,
        "gender": str(payload.get("gender", "")).strip(),
        "age": payload.get("age"),
        "request_payload": payload,
        "request_json": json.dumps(payload, ensure_ascii=False, indent=2),
        "last_summary": last_summary,
        "compare_summary": compare_summary,
        "qrcode_url": qrcode_url,
        "qrcode_token": qrcode_token,
        "upload_remote": request.remote_addr or "",
        "created_at": int(time.time()),
    }
    reports[record_id] = report

    record_ids = patient.get("record_ids", [])
    if not isinstance(record_ids, list):
        record_ids = []
    record_ids.append(record_id)
    patient.update(
        {
            "user_id": user_id,
            "phone": phone,
            "gender": report["gender"],
            "age": report["age"],
            "device_id": report["device_id"],
            "last_seen": last_summary["time"],
            "record_ids": record_ids,
            "latest_record_id": record_id,
            "latest_summary": last_summary,
        }
    )
    patient.setdefault("first_seen", last_summary["time"])
    patients[phone] = patient

    save_reports(reports)
    save_patients(patients)
    upsert_patient_db(patient)
    save_record_db(report, qrcode_token)
    return result


def recent_records() -> list[dict[str, Any]]:
    reports = list(load_reports().values())
    reports.sort(key=lambda item: item.get("created_at", 0), reverse=True)
    return reports


def backend_recent_records(limit: int = 10) -> list[dict[str, Any]]:
    init_database()
    with db_connect() as conn:
        rows = conn.execute(
            "SELECT * FROM records ORDER BY created_at DESC LIMIT ?",
            (limit,),
        ).fetchall()
    records = [row_to_record(row) for row in rows]
    for record in records:
        record["phone_masked"] = mask_phone(str(record.get("phone", "")))
    return records


def backend_users() -> list[dict[str, Any]]:
    init_database()
    with db_connect() as conn:
        rows = conn.execute(
            """
            SELECT
                patients.*,
                COUNT(records.record_id) AS record_count
            FROM patients
            LEFT JOIN records ON records.phone = patients.phone
            GROUP BY patients.phone
            ORDER BY patients.last_seen DESC
            """
        ).fetchall()

    users: list[dict[str, Any]] = []
    for row in rows:
        try:
            latest_summary = json.loads(row["latest_summary_json"] or "{}")
        except json.JSONDecodeError:
            latest_summary = {}
        latest_summary["main_tendency"] = clean_display_text(
            latest_summary.get("main_tendency"),
            "未识别",
        )
        phone = str(row["phone"] or "")
        users.append(
            {
                "phone": phone,
                "phone_masked": mask_phone(phone),
                "user_id": row["user_id"],
                "gender": clean_display_text(row["gender"], "未知"),
                "age": row["age"] if row["age"] is not None else "",
                "first_seen": row["first_seen"],
                "last_seen": row["last_seen"],
                "latest_summary": latest_summary,
                "record_count": row["record_count"],
            }
        )
    return users


def backend_user_detail(phone: str) -> dict[str, Any] | None:
    init_database()
    with db_connect() as conn:
        row = conn.execute("SELECT * FROM patients WHERE phone = ?", (phone,)).fetchone()
    if not row:
        return None
    try:
        latest_summary = json.loads(row["latest_summary_json"] or "{}")
    except json.JSONDecodeError:
        latest_summary = {}
    latest_summary["main_tendency"] = clean_display_text(
        latest_summary.get("main_tendency"),
        "未识别",
    )
    return {
        "phone": phone,
        "phone_masked": mask_phone(phone),
        "user_id": row["user_id"],
        "gender": clean_display_text(row["gender"], "未知"),
        "age": row["age"] if row["age"] is not None else "",
        "first_seen": row["first_seen"],
        "last_seen": row["last_seen"],
        "latest_summary": latest_summary,
    }


def backend_stats() -> dict[str, Any]:
    init_database()
    with db_connect() as conn:
        patient_count = conn.execute("SELECT COUNT(*) FROM patients").fetchone()[0]
        record_count = conn.execute("SELECT COUNT(*) FROM records").fetchone()[0]
    return {
        "patient_count": patient_count,
        "record_count": record_count,
        "users": backend_users(),
        "recent_records": backend_recent_records(10),
        "db_file": str(DB_FILE),
        "base_url": BASE_URL,
        "mobile_url": mobile_login_url(),
    }


def patient_detail(phone: str) -> tuple[dict[str, Any], list[dict[str, Any]]]:
    patients = load_patients()
    patient = patients.get(phone)
    if not isinstance(patient, dict):
        abort(404, description="patient not found")

    reports = load_reports()
    records = [
        reports[record_id]
        for record_id in patient.get("record_ids", [])
        if record_id in reports
    ]
    records.sort(key=lambda item: item.get("created_at", 0), reverse=True)
    return patient, records


@app.get("/")
def portal_home() -> Any:
    return render_template_string(PORTAL_TEMPLATE)


@app.get("/terminal")
def ui_home() -> Any:
    return redirect(url_for("backend_home"))


@app.get("/backend")
def backend_home() -> Any:
    return render_template_string(BACKEND_TEMPLATE, **backend_stats())


@app.get("/backend/users/<phone>")
def backend_user_records(phone: str) -> Any:
    user = backend_user_detail(phone)
    if not user:
        abort(404, description="user not found")
    records = get_patient_records_db(phone)
    return render_template_string(
        BACKEND_USER_TEMPLATE,
        user=user,
        records=records,
    )


@app.get("/backend/reports/<record_id>")
def backend_report(record_id: str) -> Any:
    report = get_record_by_id_db(record_id)
    if not report:
        abort(404, description="record not found")
    phone = str(report.get("phone", ""))
    return render_template_string(
        REPORT_TEMPLATE,
        report=report,
        detail=build_terminal_record_detail(report.get("request_payload")),
        phone_masked=mask_phone(phone),
        back_url=url_for("backend_user_records", phone=phone) if phone else url_for("backend_home"),
        back_text="返回用户记录" if phone else "返回后端管理",
    )


@app.get("/backend/mobile-login-qr.svg")
def backend_mobile_login_qr() -> Any:
    try:
        import qrcode
        import qrcode.image.svg
    except Exception as exc:
        return redirect(
            "https://api.qrserver.com/v1/create-qr-code/?size=210x210&data="
            + quote(mobile_login_url(), safe="")
        )

    image = qrcode.make(
        mobile_login_url(),
        image_factory=qrcode.image.svg.SvgPathImage,
    )
    buffer = io.BytesIO()
    image.save(buffer)
    return app.response_class(buffer.getvalue(), mimetype="image/svg+xml")


@app.post("/ui/pending-record")
def ui_pending_record() -> Any:
    abort(410, description="demo endpoint removed")


@app.get("/ui/report/<record_id>")
def ui_report(record_id: str) -> Any:
    return redirect(url_for("mobile_report", record_id=record_id))


@app.get("/r/<qrcode_token>")
def ui_qrcode_report(qrcode_token: str) -> Any:
    return redirect(url_for("mobile_home"))


@app.get("/ui/patient/<phone>")
def ui_patient(phone: str) -> Any:
    return redirect(url_for("backend_home"))


@app.get("/ui/patient/")
def ui_patient_missing_phone() -> Any:
    return redirect(url_for("mobile_home"))


@app.get("/mobile")
def mobile_home() -> Any:
    phone = phone_from_mobile_cookie()
    if phone:
        return render_template_string(
            MOBILE_LOGIN_TEMPLATE,
            phone="",
            dev_code="",
            error="",
            active_phone=phone,
            phone_masked=mask_phone(phone),
        )
    return render_template_string(
        MOBILE_LOGIN_TEMPLATE,
        phone="",
        dev_code="",
        error="",
        active_phone="",
        phone_masked="",
    )


@app.get("/mobile/manifest.json")
def mobile_manifest() -> Any:
    return jsonify(
        {
            "name": "四诊健康报告",
            "short_name": "四诊报告",
            "start_url": "/mobile",
            "scope": "/mobile",
            "display": "standalone",
            "background_color": "#f6f0e7",
            "theme_color": "#8b4a27",
            "description": "患者查看四诊检测结果和历史记录的手机端入口",
            "icons": [
                {
                    "src": "/mobile/icon.svg",
                    "sizes": "any",
                    "type": "image/svg+xml",
                    "purpose": "any maskable",
                }
            ],
        }
    )


@app.get("/mobile/icon.svg")
def mobile_icon() -> Any:
    svg = """<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128">
<rect width="128" height="128" rx="28" fill="#8b4a27"/>
<circle cx="64" cy="64" r="43" fill="#fffaf3"/>
<path d="M64 31c16 14 24 27 24 39 0 15-11 27-24 27S40 85 40 70c0-12 8-25 24-39Z" fill="#d8a15d"/>
<path d="M50 70h28M64 54v32" stroke="#6f3218" stroke-width="8" stroke-linecap="round"/>
</svg>"""
    return app.response_class(svg, mimetype="image/svg+xml")


@app.get("/mobile/sw.js")
def mobile_service_worker() -> Any:
    js = """
self.addEventListener("install", function (event) {
  self.skipWaiting();
});
self.addEventListener("activate", function (event) {
  event.waitUntil(self.clients.claim());
});
"""
    return app.response_class(js, mimetype="application/javascript")


@app.post("/mobile/send-code")
def mobile_send_code() -> Any:
    phone = str(request.form.get("phone", "")).strip()
    if not phone:
        return render_template_string(
            MOBILE_LOGIN_TEMPLATE,
            phone="",
            dev_code="",
            error="请输入手机号。",
            active_phone="",
            phone_masked="",
        )
    code = issue_verification_code(phone)
    return render_template_string(
        MOBILE_LOGIN_TEMPLATE,
        phone=phone,
        dev_code=code,
        error="",
        active_phone="",
        phone_masked="",
    )


@app.post("/mobile/login")
def mobile_login() -> Any:
    phone = str(request.form.get("phone", "")).strip()
    code = str(request.form.get("code", "")).strip()
    if not phone or not code:
        return render_template_string(
            MOBILE_LOGIN_TEMPLATE,
            phone=phone,
            dev_code="",
            error="手机号和验证码都需要填写。",
            active_phone="",
            phone_masked="",
        )
    if not verify_code(phone, code):
        return render_template_string(
            MOBILE_LOGIN_TEMPLATE,
            phone=phone,
            dev_code="",
            error="验证码不正确或已过期。",
            active_phone="",
            phone_masked="",
        )

    response = make_response(redirect(url_for("mobile_records")))
    response.set_cookie(
        "mobile_session",
        create_mobile_session(phone),
        max_age=86400 * 30,
        httponly=True,
        samesite="Lax",
    )
    return response


@app.get("/mobile/logout")
def mobile_logout() -> Any:
    response = make_response(redirect(url_for("mobile_home")))
    response.delete_cookie("mobile_session")
    return response


@app.get("/mobile/records")
def mobile_records() -> Any:
    phone = phone_from_mobile_cookie()
    if not phone:
        return redirect(url_for("mobile_home"))
    records = get_patient_records_db(phone)
    return render_template_string(
        MOBILE_RECORDS_TEMPLATE,
        phone=phone,
        phone_masked=mask_phone(phone),
        records=records,
    )


@app.get("/mobile/report/<record_id>")
def mobile_report(record_id: str) -> Any:
    phone = phone_from_mobile_cookie()
    if not phone:
        return redirect(url_for("mobile_home"))
    for report in get_patient_records_db(phone):
        if report.get("record_id") == record_id:
            return render_template_string(
                REPORT_TEMPLATE,
                report=report,
                detail=build_terminal_record_detail(report.get("request_payload")),
                phone_masked=mask_phone(phone),
            )
    abort(404, description="record not found")


@app.get("/mobile/advice")
def mobile_advice() -> Any:
    phone = phone_from_mobile_cookie()
    if not phone:
        return redirect(url_for("mobile_home"))
    template = """
<!doctype html>
<html lang="zh-CN">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>调理建议</title>
  <style>
    body { margin: 0; background: #f6f0e7; color: #2f271f; font-family: "Microsoft YaHei", "PingFang SC", sans-serif; }
    .wrap { width: min(760px, calc(100% - 28px)); margin: 22px auto 40px; }
    .card { background: #fffaf3; border: 1px solid #dfd0bb; border-radius: 16px; padding: 18px; }
    h1 { margin: 0 0 10px; font-size: 26px; }
    p, li { line-height: 1.8; color: #4b4037; }
    a { color: #8b4a27; text-decoration: none; font-weight: 700; }
  </style>
</head>
<body>
  <main class="wrap">
    <section class="card">
      <a href="/mobile/records">返回档案</a>
      <h1>调理建议</h1>
      <p>以下建议用于日常健康管理参考，不替代医生诊疗。</p>
      <ul>
        <li>近期饮食尽量清淡，减少辛辣、油腻、生冷和酒精刺激。</li>
        <li>保持规律作息，观察口苦、口气、困重、怕冷、便溏等表现是否变化。</li>
        <li>如果症状明显、持续加重，建议携带历史四诊记录咨询专业医生。</li>
      </ul>
    </section>
  </main>
</body>
</html>
"""
    return render_template_string(template)


@app.get("/health")
def health() -> Any:
    return jsonify({"status": "ok", "service": "tcm_cloud_app"})


@app.get("/api/test-record")
def api_test_record() -> Any:
    abort(410, description="demo endpoint removed")


@app.post("/api/test-record")
def api_set_test_record() -> Any:
    abort(410, description="demo endpoint removed")


@app.post("/api/upload-record")
def api_upload_record() -> Any:
    payload = validate_upload_payload(request.get_json(silent=True))
    result = create_upload_result(payload)
    return jsonify(result)


@app.post("/api/device/record/upload")
def api_device_record_upload() -> Any:
    return api_upload_record()


@app.post("/api/diagnosis")
def api_diagnosis() -> Any:
    payload = validate_upload_payload(request.get_json(silent=True))
    result = create_upload_result(payload)
    return jsonify(result)


@app.get("/report/<record_id>")
def api_report(record_id: str) -> Any:
    report = load_reports().get(record_id)
    if not report:
        abort(404, description="record not found")
    response = api_report_payload(report)
    response["raw_report"] = report
    return jsonify(response)


@app.get("/api/patient/<phone>")
def api_patient(phone: str) -> Any:
    patient, records = patient_detail(phone)
    user = {
        "user_id": patient.get("user_id", ""),
        "phone_masked": mask_phone(phone),
        "gender": patient.get("gender", ""),
        "age": patient.get("age"),
        "created_at": patient.get("first_seen", ""),
        "record_count": len(records),
    }
    return jsonify(
        {
            "ok": True,
            "user": user,
            "records": [api_record_summary(record) for record in records],
            "patient": patient,
            "raw_records": records,
        }
    )


@app.post("/api/mobile/send-code")
def api_mobile_send_code() -> Any:
    data = request.get_json(silent=True) or {}
    phone = str(data.get("phone", "")).strip()
    if not phone:
        abort(400, description="phone is required")
    code = issue_verification_code(phone)
    return jsonify(
        {
            "ok": True,
            "phone": phone,
            "expires_in": 300,
            "dev_code": code,
        }
    )


@app.post("/api/mobile/login")
def api_mobile_login() -> Any:
    data = request.get_json(silent=True) or {}
    phone = str(data.get("phone", "")).strip()
    code = str(data.get("code", "")).strip()
    if not phone or not code:
        abort(400, description="phone and code are required")
    if not verify_code(phone, code):
        abort(401, description="invalid code")
    token = create_mobile_session(phone)
    records = get_patient_records_db(phone)
    return jsonify(
        {
            "ok": True,
            "session_token": token,
            "phone": phone,
            "record_count": len(records),
        }
    )


@app.get("/api/mobile/records")
def api_mobile_records() -> Any:
    phone = phone_from_session()
    records = get_patient_records_db(phone)
    items = [
        {
            "record_id": record.get("record_id"),
            "time": record.get("last_summary", {}).get("time"),
            "main_tendency": record.get("last_summary", {}).get("main_tendency"),
            "qrcode_url": record.get("qrcode_url"),
        }
        for record in records
    ]
    return jsonify({"ok": True, "phone": phone, "records": items})


@app.get("/api/mobile/report/<record_id>")
def api_mobile_report(record_id: str) -> Any:
    phone = phone_from_session()
    reports = get_patient_records_db(phone)
    for report in reports:
        if report.get("record_id") == record_id:
            return jsonify({"ok": True, "report": report})
    abort(404, description="record not found")


@app.get("/api/qrcode/<qrcode_token>")
def api_qrcode_report(qrcode_token: str) -> Any:
    report = get_record_by_token_db(qrcode_token)
    if not report:
        abort(404, description="token not found")
    return jsonify({"ok": True, "report": report})


if __name__ == "__main__":
    ensure_storage()
    app.run(host=HOST, port=PORT)
