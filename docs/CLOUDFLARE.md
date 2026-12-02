# 部署到 Cloudflare Pages

H5 控制面板 `web/index.html` 是纯静态单文件，可直接部署到 Cloudflare Pages。

## 工作原理（重要）

部署后是 **"云端页面 + 本机桥接"** 架构：

```
浏览器打开 Cloudflare 页面 (https://xxx.pages.dev)
        │  API 请求自动发回你本机 (CORS 已开启)
        ▼
你电脑上的 web/server.py (http://127.0.0.1:8765)
        │  TCP
        ▼
ESP32 (192.168.2.230:8888) ──USB HID──► iPad
```

- 页面已内置：`GITHUB_URL` 指向 `https://github.com/ahlson/ipad-hid-esp32`，右上角 GitHub 按钮和"教程"按钮可直接用。
- 页面会检测访问来源：**本机 `127.0.0.1:8765` 打开时用相对路径**；**从 Cloudflare 域名打开时，自动把 `/cmd`、`/health`、`/endpoint` 发往 `http://127.0.0.1:8765`**。
- `server.py` 已开启 CORS（`Access-Control-Allow-Origin: *` 及 OPTIONS 预检），允许云端跨域调用。
- 可在浏览器控制台用 `localStorage.setItem('bridgeUrl','http://你的地址:8765')` 覆盖默认桥接地址。

## 使用前提（必读）

1. **你自己的电脑必须一直运行桥接服务器**（双击 `web/start_controller.bat`），并且 ESP32 与电脑在同一局域网。
2. 页面本身只是"遥控器界面"，真正控制 iPad 的指令必须经过本机桥接服务器。断电/关机的电脑无法控制。
3. **混合内容限制**：Cloudflare 页面是 HTTPS，浏览器对 HTTPS 页面请求 `http://127.0.0.1` 的策略存在差异：
   - Chrome/Edge 通常允许访问 localhost（视为安全上下文），可正常工作；
   - 若浏览器拦截，地址栏会出现"混合内容"提示，点允许；或改用下方"方案 B"的本地地址访问。
4. 若要把桥接服务器也放到公网（不依赖本机 IP 可达性），用下方 `方案 A: Cloudflare Tunnel`。

---

## 方案 A：Cloudflare Tunnel（推荐，一劳永逸）

把本机 `web/server.py`（`127.0.0.1:8765`）通过 Tunnel 暴露成公网域名，页面与之同源，彻底避开混合内容与局域网限制。

```bash
# 1. 安装 cloudflared（Windows）
winget install Cloudflare.cloudflared

# 2. 登录 Cloudflare（浏览器授权）
cloudflared tunnel login

# 3. 创建隧道
cloudflared tunnel create ipad-hid

# 4. 配置 ~/.cloudflared/config.yml：
#    tunnel: <你的隧道UUID>
#    credentials-file: <你的凭证路径>
#    ingress:
#      - hostname: ipad-hid.你的域名.com
#        service: http://127.0.0.1:8765
#      - service: http_status:404

# 5. 配置 DNS 并启动隧道
cloudflared tunnel route dns ipad-hid ipad-hid.你的域名.com
cloudflared tunnel run ipad-hid
```

再把 `web/index.html` 里的桥接地址改为该域名（或部署后在浏览器控制台执行
`localStorage.setItem('bridgeUrl','https://ipad-hid.你的域名.com')`）。

---

## 部署步骤（Pages 静态站）

### 方式 1：连接 GitHub 仓库（推荐，无需 API Token）

仓库已就绪：`https://github.com/ahlson/ipad-hid-esp32`

1. Cloudflare 控制台 → Workers & Pages → Create → Pages → Connect to Git。
2. 选择仓库 `ahlson/ipad-hid-esp32`，构建设置：
   - Framework preset: **None**
   - Build command: **留空**
   - Build output directory: **`web`**
3. 部署。以后每次 push 到 GitHub 会自动重新部署。

### 方式 2：wrangler CLI（需要 Cloudflare API Token）

```bash
npm install -g wrangler
wrangler login            # 或设置环境变量 CLOUDFLARE_API_TOKEN

cd web
wrangler pages deploy . --project-name ipad-hid-controller
```

部署完成后会给出一个 `*.pages.dev` 域名。

### 方式 3：直接拖拽（最简单）

Cloudflare 控制台 → Workers & Pages → Create → Pages → Upload assets，
把 `web/` 目录里的 `index.html` 拖进去即可。

---

## 关于 GitHub / 教程按钮

页面右上角 GitHub 按钮指向 `https://github.com/ahlson/ipad-hid-esp32`；
"教程"按钮打开仓库的 `README.md`（从烧录开始的完整教程）。两者已配置完成，无需再改占位符。
