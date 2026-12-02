# 部署到 Cloudflare Pages

H5 控制面板 `web/index.html` 是纯静态单文件，可直接部署到 Cloudflare Pages。

## 重要前提

部署到公网后，浏览器**无法直接访问你家里的 ESP32 局域网 IP**（`192.168.x.x`）。因此：

- 静态页面本身可以正常打开、显示界面、跳转到 GitHub 教程；
- 但"控制 iPad"需要一条从公网到局域网的桥接通道，二选一：

### 方案 A：Cloudflare Tunnel（推荐，安全）

把本地 `web/server.py`（监听 `127.0.0.1:8765`）通过 Cloudflare Tunnel 暴露成一个公网域名，然后页面同源访问 `/cmd`，无需改动页面代码。

```bash
# 1. 安装 cloudflared（Windows 可用 winget）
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

然后访问该域名即可，页面里的 `/cmd`、`/health` 会被转发到本地转发服务器，进而控制 ESP32。

### 方案 B：仅静态展示

只把页面放到 Cloudflare Pages，用于展示界面和教程链接；控制功能留到局域网内用 `start_controller.bat`。

## 部署步骤（Pages 静态站）

### 方式 1：wrangler CLI（需要 Cloudflare API Token）

```bash
npm install -g wrangler
wrangler login
# 或设置环境变量 CLOUDFLARE_API_TOKEN

cd web
wrangler pages deploy . --project-name ipad-hid-controller
```

部署完成后会给出一个 `*.pages.dev` 域名。

### 方式 2：连接 GitHub 仓库（推荐，无需 API Token）

1. 先把本项目推送到 GitHub。
2. Cloudflare 控制台 → Workers & Pages → Create → Pages → Connect to Git。
3. 选择仓库，构建设置：
   - Framework preset: None
   - Build command: 留空
   - Build output directory: `web`
4. 部署。以后每次 push 到 GitHub 会自动重新部署。

## 关于 GitHub 按钮

页面右上角的 GitHub 按钮指向仓库地址。推送到 GitHub 拿到地址后，把 `web/index.html` 中的 `__GITHUB_URL__` 占位符替换为实际仓库 URL 再部署即可。
