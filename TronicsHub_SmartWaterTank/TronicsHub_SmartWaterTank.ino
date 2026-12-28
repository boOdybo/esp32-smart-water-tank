// TronicsHub Smart Water Tank — ESP32 Classic (ESP32-WROOM-32)
// Hardware: HC-SR04, relay module, 3 LEDs, tank-filling pump.
// The web interface is stored in flash and does not require internet/CDNs.
// IMPORTANT: use a 5V->3.3V level shifter/voltage divider for HC-SR04 ECHO.
// IMPORTANT: relay contacts must match the pump's voltage and starting current.

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <math.h>

// ===== Adjust these settings before upload =====
static constexpr float EMPTY_CM    = 15.0f;   // calibrated empty distance for a 20 cm tank
static constexpr float FULL_CM     = 0.0f;    // theoretical full reference; HC-SR04 is not read below 2 cm
static constexpr float AUTO_ON_PCT = 15.0f;
static constexpr float AUTO_OFF_PCT = 80.0f;
static constexpr float CRITICAL_PCT = 85.0f;
static constexpr uint32_t MAX_PUMP_MS = 20UL * 60UL * 1000UL;
static constexpr bool RELAY_ACTIVE_LOW = false;

static const char* WIFI_SSID     = "";
static const char* WIFI_PASSWORD = ""; // Empty only if the Wi-Fi network has no password

// Local access point stays available even if the router/internet is down.
// CHANGE THIS PASSWORD before use (>= 8 characters).
static const char* AP_SSID = "Smart-Tank-Demo";
static const char* AP_PASSWORD = "CHANGE-THIS-AP-PASS";

// The browser asks for these credentials when opening the dashboard.
// CHANGE BOTH defaults before exposing the device to any network.
static const char* WEB_USERNAME = "demo-admin";
static const char* WEB_PASSWORD = "CHANGE-THIS-WEB-PASS";

// ESP32-WROOM-32 GPIO assignments from the original project.
static constexpr uint8_t TRIG_PIN   = 5;
static constexpr uint8_t ECHO_PIN   = 18; // input only; fine for echo
static constexpr uint8_t RELAY_PIN  = 14;
static constexpr uint8_t RED_PIN    = 22;
static constexpr uint8_t YELLOW_PIN = 21;
static constexpr uint8_t GREEN_PIN  = 19;

// Unlike the original code, perform ONE short sensor read per time slice.
static constexpr uint32_t SAMPLE_INTERVAL_MS = 90;
static constexpr uint32_t ECHO_TIMEOUT_US = 25000;
static constexpr uint8_t  FILTER_SIZE = 5;
static constexpr uint8_t  MAX_BAD_SAMPLES = 5;
static constexpr uint32_t SENSOR_MAX_AGE_MS = 1500;
static constexpr uint32_t WIFI_RETRY_MS = 10000;

#if defined(CONFIG_IDF_TARGET_ESP32)
// Code written for original ESP32, where GPIO34 is available.
#else
#warning "GPIO34 and the selected pinout require a classic ESP32. Change pins for other ESP32 variants."
#endif

WebServer server(80);

enum Mode : uint8_t { AUTO_MODE, MANUAL_MODE };
enum Trip : uint8_t { NO_TRIP, OVERFLOW_TRIP, RUNTIME_TRIP };

Mode mode = AUTO_MODE;
Trip tripReason = NO_TRIP;
bool pumpOn = false;
bool sensorValid = false;
float distanceCm = NAN;
float levelPct = NAN;
uint32_t pumpStartedMs = 0;
uint32_t lastSampleMs = 0;
uint32_t lastGoodMs = 0;
uint32_t lastWifiTryMs = 0;
bool stationWasConnected = false;
uint8_t badSamples = 0;
uint8_t windowCount = 0;
uint8_t windowIndex = 0;
float readings[FILTER_SIZE] = {0};

const char PAGE[] PROGMEM = R"HTML(
<!doctype html>
<html lang="ar" dir="rtl">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0B1C34">
<title>TronicsHub | Smart Tank Control</title>
<style>
:root{--navy:#0b1c34;--navy2:#102846;--blue:#156cdb;--blue2:#e9f2ff;--ink:#182941;--sub:#78879c;--line:#e5ebf2;--surface:#fff;--canvas:#f4f7fb;--success:#12a47a;--warning:#e5a328;--danger:#dc4e5b;--radius:20px}
*{box-sizing:border-box}html{scroll-behavior:smooth}body{margin:0;background:var(--canvas);color:var(--ink);font-family:"Segoe UI",Tahoma,Arial,sans-serif;font-size:14px;line-height:1.65}button{font:inherit}button:focus-visible,a:focus-visible{outline:3px solid #7db6ff;outline-offset:3px}button{cursor:pointer}button:disabled{opacity:.42;cursor:not-allowed}a{text-decoration:none;color:inherit}.app{display:grid;grid-template-columns:235px minmax(0,1fr);min-height:100vh}.sidebar{background:var(--navy);color:#fff;padding:27px 19px;display:flex;flex-direction:column;gap:26px;min-width:0}.brand{display:flex;align-items:center;gap:11px;padding:2px 8px}.brand-mark{width:42px;height:42px;border:1px solid #4a719a;border-radius:12px;display:grid;place-items:center;color:#fff;font-size:18px;font-weight:900;letter-spacing:-2px}.brand-title{font-size:17px;font-weight:800;letter-spacing:.15px;line-height:1.3}.brand-caption{font-size:10px;letter-spacing:1.3px;color:#89a9ca;direction:ltr;text-align:left}.side-caption{font-size:11px;color:#849cb8;padding:0 14px;margin:0 0 10px}.side-links{display:grid;gap:6px}.navlink{display:flex;gap:12px;align-items:center;padding:12px 14px;border-radius:11px;color:#b3c5d8;font-weight:600;transition:background .2s}.navlink.active,.navlink:hover{background:#193757;color:#fff}.nav-icon{width:20px;font-size:17px;line-height:1;text-align:center}.sidebar-bottom{margin-top:auto;background:#152f4c;border:1px solid #254563;border-radius:15px;padding:15px}.sidebar-bottom strong{display:block;font-size:12px;margin:4px 0}.sidebar-bottom p{font-size:11px;color:#a0b7cd;margin:4px 0 0}.device-name{font-size:11px;color:#86a7c9;letter-spacing:1.4px}.content{padding:31px clamp(20px,4vw,57px) 34px;max-width:1500px;width:100%;margin:auto;min-width:0}.topbar{display:flex;align-items:flex-start;justify-content:space-between;gap:16px;margin-bottom:25px}.eyebrow{color:var(--blue);font-size:12px;font-weight:800;letter-spacing:.9px;margin-bottom:4px}h1{font-size:clamp(23px,2.5vw,33px);line-height:1.3;letter-spacing:-.35px;margin:0}h2{font-size:18px;margin:0;line-height:1.4}h3{font-size:14px;margin:0;font-weight:800}p{margin:0}.desc{color:var(--sub);margin-top:7px;font-size:13px}.top-status{display:flex;align-items:center;gap:8px;border:1px solid var(--line);border-radius:100px;background:#fff;padding:10px 15px;white-space:nowrap;font-weight:700;font-size:12px;box-shadow:0 3px 14px #132b4810}.dot{width:8px;height:8px;border-radius:50%;background:#adb7c3;flex:0 0 auto}.dot.online{background:var(--success);box-shadow:0 0 0 4px #12a47a19}.dot.offline{background:var(--danger)}.notice{margin-bottom:18px;padding:12px 16px;border:1px solid #c6dfef;background:#f0f8fd;color:#22527d;border-radius:13px;font-weight:600;display:none}.notice.show{display:block}.notice.danger{background:#fff0f1;border-color:#f7cdd3;color:#a82c3a}.layout{display:grid;grid-template-columns:minmax(0,1.2fr) minmax(300px,.8fr);gap:18px;align-items:start}.main-column,.side-column{display:grid;gap:18px;min-width:0}.card{background:var(--surface);border:1px solid var(--line);border-radius:var(--radius);box-shadow:0 9px 24px #19334a08;overflow:hidden}.card-pad{padding:22px 24px}.card-header{display:flex;align-items:flex-start;justify-content:space-between;gap:12px;margin-bottom:20px}.hint{font-size:12px;color:var(--sub);margin-top:4px}.pill{font-size:11px;font-weight:800;border-radius:100px;padding:5px 11px;background:#ecf5ff;color:#2864b7;white-space:nowrap}.pill.good{background:#e5f8f0;color:#118665}.pill.bad{background:#fff0f2;color:#cb4450}.tank-grid{display:grid;grid-template-columns:minmax(0,1fr) 220px;gap:22px;align-items:center}.reading-label{font-size:13px;font-weight:600;color:var(--sub)}.big-reading{font-size:clamp(52px,6vw,75px);font-weight:800;line-height:1.12;letter-spacing:-2px;font-variant-numeric:tabular-nums;direction:ltr;text-align:right}.big-reading span{font-size:31px;color:#7c9cbf;margin-left:3px}.read-status{display:inline-flex;align-items:center;gap:8px;margin:10px 0 26px;background:#e9f7f2;color:#0d8d65;border-radius:9px;padding:5px 10px;font-weight:700;font-size:12px}.progress-track{height:11px;background:#ebf1f8;border-radius:10px;overflow:hidden;direction:ltr}.progress-value{width:0%;height:100%;border-radius:10px;background:var(--blue);transition:width .7s ease}.scale{display:flex;justify-content:space-between;color:#92a0b1;margin-top:9px;font-size:11px;direction:ltr}.mini-label{font-size:12px;color:var(--sub);margin-top:23px}.leds{display:flex;gap:20px;margin-top:13px;flex-wrap:wrap}.led-unit{display:flex;align-items:center;gap:7px;color:#7f8da2;font-size:12px;font-weight:700}.led{width:11px;height:11px;border-radius:50%;background:var(--led);opacity:.28}.led.active{opacity:1;box-shadow:0 0 0 4px color-mix(in srgb,var(--led),transparent 84%)}.tank-scene{height:280px;display:flex;align-items:center;justify-content:center;position:relative}.tank-shell{width:154px;height:250px;position:relative;border:5px solid #a9c1d6;border-top:7px solid #89a9c3;border-radius:15px 15px 26px 26px;overflow:hidden;background:#f8fbff;box-shadow:inset 0 0 0 5px #ffffffb5,0 16px 26px #c7dced55}.tank-water{position:absolute;bottom:0;left:0;right:0;height:0%;background:#40a9e8;opacity:.86;transition:height .8s ease}.tank-water:before{content:"";position:absolute;top:-6px;left:-15%;width:130%;height:13px;background:#82c8f1;border-radius:50%;animation:wave 3s ease-in-out infinite alternate}.tank-water:after{content:"";position:absolute;inset:0;border-left:1px solid #ffffff44}.tank-mark{position:absolute;z-index:1;width:24px;right:0;border-top:2px solid #6c8fa799}.tank-mark:nth-of-type(2){top:10%}.tank-mark:nth-of-type(3){top:50%}.tank-mark:nth-of-type(4){top:80%}.tank-scale{position:absolute;right:calc(50% + 89px);height:242px;top:18px;display:flex;flex-direction:column;justify-content:space-between;font-size:11px;color:#96a7b7;direction:ltr}.sensor-arch{position:absolute;top:0;left:50%;transform:translateX(-50%);background:#233c5b;color:#cfe4f5;padding:2px 12px;border-radius:0 0 7px 7px;font-size:9px;z-index:3;letter-spacing:.8px}@keyframes wave{to{transform:translateX(8px)}}.kpi-grid{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:12px}.kpi{border:1px solid var(--line);border-radius:15px;padding:15px 16px;min-width:0}.kpi .kpi-icon{width:33px;height:33px;border-radius:10px;display:grid;place-items:center;background:#eaf3ff;color:var(--blue);font-size:17px;margin-bottom:13px}.kpi-name{color:var(--sub);font-size:11px;margin-bottom:4px}.kpi-value{font-size:20px;font-weight:800;line-height:1.3;direction:ltr;text-align:right;white-space:nowrap}.kpi-foot{font-size:10px;color:#8998aa;margin-top:4px}.mode-buttons{display:grid;grid-template-columns:1fr 1fr;padding:5px;background:#edf2f8;border-radius:12px;gap:5px;margin:18px 0}.mode-btn{padding:11px 6px;border:1px solid transparent;border-radius:9px;background:transparent;color:#7890a5;font-size:13px;font-weight:800}.mode-btn.selected{background:#fff;border-color:#e4ebf4;box-shadow:0 4px 11px #16417317;color:var(--blue)}.pump-box{display:flex;align-items:center;justify-content:space-between;gap:10px;padding:16px;border-radius:13px;border:1px solid var(--line);background:#fcfdff}.pump-head{display:flex;align-items:center;gap:10px}.pump-illustration{width:42px;height:42px;display:grid;place-items:center;background:#edf4ff;border-radius:12px;color:#216cbd;font-size:21px}.pump-detail strong{display:block}.pump-detail small{color:var(--sub);font-size:11px}.pump-state{display:inline-flex;align-items:center;gap:5px;color:#5a6d81;background:#edf1f5;padding:5px 11px;border-radius:100px;font-size:12px;font-weight:800;direction:ltr}.pump-state.running{background:#e5f8f0;color:#118b67}.action-group{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-top:16px}.btn{border:0;border-radius:11px;padding:13px 10px;font-weight:800;transition:filter .15s,transform .15s;font-size:13px}.btn:active:not(:disabled){transform:scale(.98)}.btn-primary{background:var(--blue);color:#fff}.btn-outline{border:1px solid #cbd9ea;color:#2b4668;background:#fff}.btn-reset{border:1px solid #f0b4b9;color:#b83748;background:#fff5f5;margin-top:12px;width:100%}.btn:hover:not(:disabled){filter:brightness(.96)}.info-msg{display:flex;gap:8px;align-items:flex-start;color:#8290a3;font-size:11px;line-height:1.8;margin-top:15px}.threshold-row{display:grid;grid-template-columns:repeat(3,1fr);gap:11px;margin-top:15px}.threshold-box{background:#f4f7fb;padding:12px 9px;border-radius:11px;text-align:center}.threshold-box strong{display:block;font-size:19px;color:#1f466f;direction:ltr}.threshold-box small{color:var(--sub);font-size:10px}.trend-wrap{height:180px;position:relative;direction:ltr}.trend-wrap canvas{width:100%;height:100%;display:block}.trend-footer{display:flex;align-items:center;justify-content:space-between;margin-top:10px;color:#8b9aaf;font-size:11px;gap:12px}.legend{display:inline-flex;align-items:center;gap:6px}.legend:before{content:"";display:inline-block;width:18px;height:3px;border-radius:8px;background:var(--blue)}.meta-grid{display:grid;gap:0}.meta-row{padding:11px 0;display:flex;justify-content:space-between;gap:12px;border-bottom:1px solid var(--line);font-size:12px}.meta-row:last-child{border-bottom:0}.meta-label{color:var(--sub)}.meta-value{font-weight:700;direction:ltr;unicode-bidi:plaintext;text-align:left;overflow-wrap:anywhere}.footer{text-align:center;color:#a1aebe;font-size:11px;padding:25px 0 0;direction:ltr;letter-spacing:.5px}.toast{position:fixed;bottom:28px;left:28px;z-index:200;padding:12px 19px;border-radius:11px;background:#183550;color:#fff;box-shadow:0 12px 40px #091e3760;opacity:0;pointer-events:none;transform:translateY(10px);transition:.25s;max-width:min(380px,90vw);font-weight:600}.toast.visible{opacity:1;transform:translateY(0)}.toast.error{background:#a72e3d}
@media(max-width:1160px){.layout{grid-template-columns:1fr}.side-column{grid-template-columns:repeat(2,minmax(0,1fr));align-items:start}.side-column .card:last-child{grid-column:1/-1}.tank-grid{grid-template-columns:1fr 220px}}
@media(max-width:790px){.app{display:block}.sidebar{padding:13px 19px;display:flex;flex-direction:row;align-items:center;justify-content:space-between;gap:10px}.brand{padding:0}.brand-mark{width:36px;height:36px;font-size:15px}.brand-title{font-size:15px}.side-caption,.side-links,.sidebar-bottom{display:none}.device-name{font-size:10px;max-width:90px;text-align:left}.content{padding:24px 15px 28px}.topbar{align-items:center}.top-status{padding:8px 10px;font-size:11px}.side-column{grid-template-columns:1fr}.side-column .card:last-child{grid-column:auto}}
@media(max-width:500px){.topbar{align-items:flex-start}.top-status{margin-top:4px}.top-status span:last-child{max-width:78px;overflow:hidden;text-overflow:ellipsis}h1{font-size:24px}.card-pad{padding:18px 16px}.tank-grid{grid-template-columns:1fr 128px;gap:8px}.tank-scene{height:230px}.tank-shell{width:104px;height:202px}.tank-scale{right:calc(50% + 58px);height:200px;top:14px;font-size:9px}.tank-water:before{top:-5px}.sensor-arch{font-size:8px;padding:1px 5px}.big-reading{font-size:47px}.big-reading span{font-size:23px}.read-status{margin-bottom:19px}.leds{gap:9px}.led-unit{font-size:10px}.kpi-grid{gap:8px}.kpi{padding:11px 9px}.kpi-value{font-size:16px}.kpi-foot{font-size:9px}.threshold-row{gap:6px}.threshold-box strong{font-size:17px}.threshold-box{padding:10px 5px}}
@media(prefers-reduced-motion:reduce){*,*:before,*:after{animation:none!important;transition:none!important}}
</style>
</head>
<body>
<div class="app">
  <aside class="sidebar">
    <div class="brand"><div class="brand-mark" aria-label="TronicsHub">TH</div><div><div class="brand-title" dir="ltr">TronicsHub</div><div class="brand-caption">SMART SYSTEMS</div></div></div>
    <div class="side-links"><div class="side-caption">لوحة التحكم</div><a class="navlink active" href="#overview"><span class="nav-icon">◫</span>نظرة عامة</a><a class="navlink" href="#control"><span class="nav-icon">⏻</span>التحكم بالمضخة</a><a class="navlink" href="#analytics"><span class="nav-icon">⌁</span>المراقبة اللحظية</a><a class="navlink" href="#device"><span class="nav-icon">⚙</span>حالة الجهاز</a></div>
    <div class="sidebar-bottom"><div class="device-name">DEVICE ID · TANK-01</div><strong>Water Management System</strong><p>نظام مراقبة مستوى المياه والتحكم في المضخة باستخدام ESP32.</p></div>
  </aside>
  <main class="content">
    <header class="topbar"><div><div class="eyebrow">SMART WATER MANAGEMENT</div><h1>لوحة مراقبة الخزان</h1><p class="desc">قياس مباشر لمستوى المياه وتحكم آمن في المضخة.</p></div><div class="top-status"><span id="netDot" class="dot"></span><span id="netText">جاري الاتصال...</span></div></header>
    <div id="alert" class="notice" role="alert"></div>
    <div class="layout" id="overview">
      <div class="main-column">
        <section class="card card-pad"><div class="card-header"><div><h2>مستوى المياه الحالي</h2><p class="hint">قراءة مباشرة من حساس Ultrasonic</p></div><span id="levelBadge" class="pill">في انتظار القراءة</span></div>
          <div class="tank-grid"><div><div class="reading-label">نسبة الامتلاء</div><div class="big-reading" id="levelValue">--<span>%</span></div><div id="levelStatus" class="read-status">● جاري القياس</div><div class="progress-track"><div id="progress" class="progress-value"></div></div><div class="scale"><span>0%</span><span>25%</span><span>50%</span><span>75%</span><span>100%</span></div><div class="mini-label">مؤشرات مستوى المياه</div><div class="leds"><span class="led-unit"><i id="ledLow" class="led" style="--led:#11a678"></i>منخفض</span><span class="led-unit"><i id="ledMid" class="led" style="--led:#e7ad32"></i>متوسط</span><span class="led-unit"><i id="ledHigh" class="led" style="--led:#e45261"></i>مرتفع</span></div></div>
            <div class="tank-scene"><div class="tank-scale"><span>100%</span><span>50%</span><span>0%</span></div><div class="tank-shell"><div class="sensor-arch">ULTRASONIC</div><div class="tank-water" id="tankWater"></div><div class="tank-mark"></div><div class="tank-mark"></div><div class="tank-mark"></div></div></div></div>
        </section>
        <div class="kpi-grid"><section class="kpi"><div class="kpi-icon">↕</div><div class="kpi-name">المسافة المقاسة</div><div id="distanceValue" class="kpi-value">-- cm</div><div class="kpi-foot">Ultrasonic distance</div></section><section class="kpi"><div class="kpi-icon">◉</div><div class="kpi-name">حالة الحساس</div><div id="sensorValue" class="kpi-value" style="font-size:16px">بانتظار قراءة</div><div class="kpi-foot">Sensor health</div></section><section class="kpi"><div class="kpi-icon">◷</div><div class="kpi-name">آخر تحديث</div><div id="timeValue" class="kpi-value" style="font-size:18px">--:--</div><div class="kpi-foot">Live updates</div></section></div>
        <section class="card card-pad" id="analytics"><div class="card-header"><div><h2>سجل مستوى المياه</h2><p class="hint">تغيّر نسبة الامتلاء خلال آخر 60 قراءة</p></div><span class="pill">LIVE</span></div><div class="trend-wrap"><canvas id="chart" aria-label="رسم بياني لمستوى المياه" role="img"></canvas></div><div class="trend-footer"><span class="legend">نسبة الامتلاء</span><span>البيانات محفوظة مؤقتًا في المتصفح</span></div></section>
      </div>
      <div class="side-column">
        <section class="card card-pad" id="control"><div class="card-header"><div><h2>التحكم في المضخة</h2><p class="hint">اختر وضع التشغيل المناسب</p></div><span id="modeBadge" class="pill">AUTO</span></div><h3>وضع التشغيل</h3><div class="mode-buttons"><button class="mode-btn selected" id="autoBtn" type="button" onclick="sendCommand('mode','auto')">◈ &nbsp;تلقائي</button><button class="mode-btn" id="manualBtn" type="button" onclick="sendCommand('mode','manual')">☷ &nbsp;يدوي</button></div><div class="pump-box"><div class="pump-head"><div class="pump-illustration">⏻</div><div class="pump-detail"><strong>مضخة المياه</strong><small id="pumpSub">في انتظار الاتصال</small></div></div><span class="pump-state" id="pumpState">OFF</span></div><div class="action-group"><button class="btn btn-primary" id="pumpOnBtn" type="button" onclick="sendCommand('pump','on')" disabled>تشغيل المضخة</button><button class="btn btn-outline" id="pumpOffBtn" type="button" onclick="sendCommand('pump','off')" disabled>إيقاف المضخة</button></div><button id="resetBtn" class="btn btn-reset" type="button" onclick="sendCommand('reset','1')" hidden>إعادة ضبط إيقاف الأمان</button><p class="info-msg">ⓘ التحكم اليدوي متاح في الوضع اليدوي فقط. تعمل وسائل الحماية في كلا الوضعين.</p></section>
        <section class="card card-pad"><div class="card-header"><div><h2>إعدادات التحكم الآلي</h2><p class="hint">حدود التشغيل والحماية المعتمدة لخزان عمقه 20 سم</p></div></div><div class="threshold-row"><div class="threshold-box"><strong id="onLimit">15%</strong><small>بدء الملء</small></div><div class="threshold-box"><strong id="offLimit">80%</strong><small>إيقاف الملء</small></div><div class="threshold-box"><strong id="criticalLimit">85%</strong><small>فصل الطوارئ</small></div></div><p class="info-msg">ⓘ يبدأ الملء عند 15% ويتوقف عند 80%. يفصل النظام المضخة اضطراريًا عند 85% (قرابة 3 سم بين سطح الماء والحساس).</p></section>
        <section class="card card-pad" id="device"><div class="card-header"><div><h2>تفاصيل النظام</h2><p class="hint">الاتصال وحالة وحدة التحكم</p></div></div><div class="meta-grid"><div class="meta-row"><span class="meta-label">المتحكم</span><span class="meta-value">ESP32</span></div><div class="meta-row"><span class="meta-label">حالة Wi-Fi</span><span id="wifiValue" class="meta-value">--</span></div><div class="meta-row"><span class="meta-label">عنوان الجهاز</span><span id="ipValue" class="meta-value">--</span></div><div class="meta-row"><span class="meta-label">مدة التشغيل</span><span id="uptimeValue" class="meta-value">--</span></div><div class="meta-row"><span class="meta-label">حماية المضخة</span><span id="safeValue" class="meta-value">--</span></div></div></section>
      </div>
    </div>
    <footer class="footer">TRONICSHUB · ONE CIRCUIT AT A TIME · SMART WATER CONTROL</footer>
  </main>
</div>
<div class="toast" id="toast" role="status"></div>
<script>
'use strict';
const $ = (id) => document.getElementById(id);
const demo = location.protocol === 'file:' || new URLSearchParams(location.search).has('demo');
const demoData = {valid:true,level:56.4,distance:8.72,pump:false,mode:'auto',safety:false,reason:'',onThreshold:15,offThreshold:80,criticalThreshold:85,wifi:true,ip:'192.168.4.1',uptime:180,status:'MEDIUM'};
let online = false, lastData = null, locked = false, refreshing = false, history = [], toastTimeout = null;
function toast(message, isError=false){const el=$('toast');el.textContent=message;el.classList.toggle('error',isError);el.classList.add('visible');clearTimeout(toastTimeout);toastTimeout=setTimeout(()=>el.classList.remove('visible'),3300)}
function setConnection(active){online=active;$('netDot').className='dot '+(active?'online':'offline');$('netText').textContent=active?(demo?'وضع تجريبي':'الجهاز متصل'):'انقطع الاتصال';}
function setText(id,v){$(id).textContent=v;}
function alertMessage(message,danger){const el=$('alert');el.className='notice'+(message?' show':'')+(danger?' danger':'');el.textContent=message||'';}
function render(d){lastData=d;setConnection(true);const ok=Boolean(d.valid)&&Number.isFinite(Number(d.level));const pct=ok?Math.max(0,Math.min(100,Number(d.level))):0;const low=pct<=40, high=pct>=70;
$('levelValue').innerHTML=(ok?pct.toFixed(1):'--')+'<span>%</span>';
setText('distanceValue',ok?Number(d.distance).toFixed(1)+' cm':'-- cm');setText('sensorValue',ok?'يعمل جيدًا':'قراءة غير متاحة');
setText('levelStatus',!ok?'● لا توجد قراءة':low?'● مستوى منخفض':high?'● مستوى مرتفع':'● مستوى متوسط');
$('levelStatus').style.background=!ok?'#fff1f0':low?'#e6f7f1':high?'#fff1f1':'#edf5ff';$('levelStatus').style.color=!ok?'#b03742':low?'#118363':high?'#b93444':'#2864b7';
setText('levelBadge',!ok?'الحساس غير متاح':low?'LOW LEVEL':high?'HIGH LEVEL':'NORMAL LEVEL');$('levelBadge').className='pill'+(!ok||high?' bad':low?' good':'');
$('tankWater').style.height=pct+'%';$('progress').style.width=pct+'%';$('progress').style.background=low?'#12a47a':high?'#dc4e5b':'#156cdb';
$('ledLow').classList.toggle('active',ok&&low);$('ledMid').classList.toggle('active',ok&&!low&&!high);$('ledHigh').classList.toggle('active',ok&&high);
const manual=d.mode==='manual';$('autoBtn').classList.toggle('selected',!manual);$('manualBtn').classList.toggle('selected',manual);setText('modeBadge',manual?'MANUAL':'AUTOMATIC');
const running=Boolean(d.pump);setText('pumpState',running?'ON':'OFF');$('pumpState').classList.toggle('running',running);setText('pumpSub',running?'المضخة قيد التشغيل':'المضخة متوقفة');
$('pumpOnBtn').disabled=locked||!manual||running||!ok||Boolean(d.safety)||pct>=Number(d.criticalThreshold||85);$('pumpOffBtn').disabled=locked||!manual||!running;$('autoBtn').disabled=locked;$('manualBtn').disabled=locked;$('resetBtn').hidden=!d.safety;$('resetBtn').disabled=locked||!ok||pct>=Number(d.criticalThreshold||85);
setText('onLimit',Number(d.onThreshold||15)+'%');setText('offLimit',Number(d.offThreshold||80)+'%');setText('criticalLimit',Number(d.criticalThreshold||85)+'%');
setText('wifiValue',d.wifi?'متصل بالشبكة':'شبكة الجهاز المحلية');setText('ipValue',d.ip||'--');const sec=Number(d.uptime||0);setText('uptimeValue',Math.floor(sec/3600)+'س '+Math.floor(sec%3600/60)+'د');setText('safeValue',d.safety?'إيقاف أمان نشط':'سليم');
setText('timeValue',new Date().toLocaleTimeString('ar-EG',{hour:'2-digit',minute:'2-digit',second:'2-digit'}));
if(d.safety)alertMessage('تم إيقاف المضخة للحماية: '+({runtime:'انتهاء الحد الأقصى لمدة التشغيل',overflow:'وصول المياه إلى مستوى خطر'}[d.reason]||'سبب حماية غير معروف')+'. يجب معالجة السبب ثم استخدام إعادة الضبط.',true);
else if(!ok)alertMessage('تحذير: لا توجد قراءة موثوقة من حساس المياه. المضخة متوقفة حتى عودة القياسات.',true);
else if(demo)alertMessage('وضع معاينة الواجهة: البيانات والأوامر محاكاة وليست متصلة بمضخة فعلية.',false);
else alertMessage('',false);
history.push(ok?pct:null);if(history.length>60)history.shift();drawChart();}
function drawChart(){const canvas=$('chart');const width=Math.max(280,Math.floor(canvas.getBoundingClientRect().width));const height=Math.max(140,Math.floor(canvas.getBoundingClientRect().height));const dpr=Math.min(2,window.devicePixelRatio||1);canvas.width=width*dpr;canvas.height=height*dpr;const ctx=canvas.getContext('2d');ctx.scale(dpr,dpr);ctx.clearRect(0,0,width,height);const l=32,r=10,t=9,b=25,ww=width-l-r,hh=height-t-b;
ctx.font='11px Segoe UI, Tahoma, sans-serif';ctx.textAlign='right';ctx.textBaseline='middle';for(let v=0;v<=100;v+=25){const y=t+hh*(1-v/100);ctx.beginPath();ctx.strokeStyle='#e6edf5';ctx.lineWidth=1;ctx.moveTo(l,y);ctx.lineTo(width-r,y);ctx.stroke();ctx.fillStyle='#9aa8b9';ctx.fillText(v+'%',l-6,y)}ctx.textAlign='left';ctx.fillText('60s',l,height-6);ctx.textAlign='right';ctx.fillText('الآن',width-r,height-6);
if(history.length===0)return;ctx.strokeStyle='#156cdb';ctx.lineWidth=2.7;ctx.lineCap='round';ctx.lineJoin='round';ctx.beginPath();let wasActive=false;for(let i=0;i<history.length;i++){const val=history[i];if(val===null){wasActive=false;continue}const x=l+(i/(Math.max(59,history.length-1)))*ww,y=t+hh*(1-val/100);if(!wasActive)ctx.moveTo(x,y);else ctx.lineTo(x,y);wasActive=true}ctx.stroke();const last=history[history.length-1];if(last!==null){const x=l+((history.length-1)/59)*ww,y=t+hh*(1-last/100);ctx.fillStyle='#fff';ctx.strokeStyle='#156cdb';ctx.lineWidth=2.4;ctx.beginPath();ctx.arc(x,y,4,0,Math.PI*2);ctx.fill();ctx.stroke()}}
async function getJSON(url){const ctl=new AbortController();const timer=setTimeout(()=>ctl.abort(),2500);try{const res=await fetch(url,{cache:'no-store',signal:ctl.signal});if(!res.ok)throw Error('HTTP '+res.status);return await res.json()}finally{clearTimeout(timer)}}
async function refresh(){if(refreshing||locked)return;refreshing=true;try{if(demo){simulateDemo();render({...demoData});}else{const data=await getJSON('/api');render(data)}}catch(err){setConnection(false);alertMessage('تعذر الاتصال بالجهاز. تحقق من الشبكة أو من تشغيل ESP32.',true);if(lastData){$('pumpOnBtn').disabled=true;$('pumpOffBtn').disabled=true;$('autoBtn').disabled=true;$('manualBtn').disabled=true;$('resetBtn').disabled=true}}finally{refreshing=false}}
function simulateDemo(){if(demoData.pump)demoData.level=Math.min(100,demoData.level+.65);else demoData.level=Math.max(0,demoData.level-.11);if(demoData.mode==='auto'){if(demoData.level<=15)demoData.pump=true;if(demoData.level>=80)demoData.pump=false}if(demoData.level>=85&&!demoData.safety){demoData.pump=false;demoData.safety=true;demoData.reason='overflow'}demoData.level=Math.round(demoData.level*10)/10;demoData.distance=20-(demoData.level/100)*20;demoData.uptime++}
async function sendCommand(kind,value){if(locked||!online)return;locked=true;try{if(demo){if(kind==='mode'){demoData.mode=value;demoData.pump=false;}else if(kind==='pump'){demoData.pump=value==='on';}else if(kind==='reset'){demoData.safety=false;demoData.reason='';}render({...demoData});toast('تم تنفيذ الأمر في المحاكاة');return}
const target=kind==='reset'?'/reset':('/'+kind+'?value='+encodeURIComponent(value));const ctl=new AbortController();const timer=setTimeout(()=>ctl.abort(),3000);let response;try{response=await fetch(target,{method:'POST',cache:'no-store',signal:ctl.signal})}finally{clearTimeout(timer)}if(!response.ok)throw new Error((await response.text())||'تعذر تنفيذ الأمر');toast('تم إرسال الأمر بنجاح');
} catch(err){toast('تعذر تنفيذ الأمر: '+err.message,true)}finally{locked=false;await refresh()}}
window.addEventListener('resize',()=>drawChart());window.addEventListener('load',()=>{drawChart();refresh();setInterval(refresh,1000)});
</script>
</body>
</html>

)HTML";

void setPumpOutput(bool on) {
  digitalWrite(RELAY_PIN, (on ^ RELAY_ACTIVE_LOW) ? HIGH : LOW);
}

void stopPump() {
  if (pumpOn) {
    pumpOn = false;
    setPumpOutput(false);
    Serial.println("PUMP: OFF");
  }
}

bool sensorFresh() {
  return sensorValid && (uint32_t)(millis() - lastGoodMs) < SENSOR_MAX_AGE_MS;
}

bool mayRunPump() {
  return sensorFresh() && tripReason == NO_TRIP &&
         isfinite(levelPct) && levelPct < CRITICAL_PCT;
}

bool startPump() {
  if (pumpOn) return true;       // never reset the watchdog on repeated ON commands
  if (!mayRunPump()) return false;
  pumpOn = true;
  pumpStartedMs = millis();     // watchdog tracks the whole continuous ON period
  setPumpOutput(true);
  Serial.println("PUMP: ON");
  return true;
}

void latchTrip(Trip reason) {
  if (tripReason == NO_TRIP) tripReason = reason;
  stopPump();
  Serial.print("SAFETY TRIP: "); Serial.println((int)tripReason);
}

void setLedIndicators() {
  if (!sensorValid || !isfinite(levelPct)) {
    digitalWrite(RED_PIN, LOW);
    digitalWrite(YELLOW_PIN, LOW);
    digitalWrite(GREEN_PIN, LOW);
    return;
  }
  bool low = levelPct <= 40.0f;
  bool high = levelPct >= 70.0f;
  digitalWrite(GREEN_PIN, low ? HIGH : LOW);
  digitalWrite(YELLOW_PIN, (!low && !high) ? HIGH : LOW);
  digitalWrite(RED_PIN, high ? HIGH : LOW);
}

void invalidateSensor() {
  if (sensorValid) Serial.println("SENSOR: invalid - pump stopped");
  sensorValid = false;
  distanceCm = NAN;
  levelPct = NAN;
  windowCount = 0;    // Require a fresh set of samples to recover
  windowIndex = 0;
  stopPump();
  setLedIndicators();
}

float readDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(3);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  // pulseIn can block for at most 25 ms per 90 ms time slice.
  unsigned long pulseUs = pulseIn(ECHO_PIN, HIGH, ECHO_TIMEOUT_US);
  if (pulseUs == 0) return NAN;
  float cm = (pulseUs * 0.0343f) * 0.5f;
  if (!isfinite(cm) || cm < 2.0f || cm > 400.0f) return NAN;
  return cm;
}

float medianOfWindow() {
  float temp[FILTER_SIZE];
  for (uint8_t i = 0; i < FILTER_SIZE; i++) temp[i] = readings[i];
  for (uint8_t i = 1; i < FILTER_SIZE; i++) {
    float x = temp[i];
    int j = (int)i - 1;
    while (j >= 0 && temp[j] > x) {
      temp[j + 1] = temp[j]; j--;
    }
    temp[j + 1] = x;
  }
  return temp[FILTER_SIZE / 2];
}

void doSensorStep() {
  uint32_t now = millis();
  if ((uint32_t)(now - lastSampleMs) < SAMPLE_INTERVAL_MS) return;
  lastSampleMs = now;

  float sample = readDistanceCm();
  if (!isfinite(sample)) {
    if (badSamples < 255) badSamples++;
    if (badSamples >= MAX_BAD_SAMPLES) invalidateSensor();
    return;
  }
  badSamples = 0;
  readings[windowIndex] = sample;
  windowIndex = (uint8_t)((windowIndex + 1) % FILTER_SIZE);
  if (windowCount < FILTER_SIZE) windowCount++;
  if (windowCount < FILTER_SIZE) return;

  distanceCm = medianOfWindow();
  levelPct = constrain((EMPTY_CM - distanceCm) * 100.0f / (EMPTY_CM - FULL_CM), 0.0f, 100.0f);
  sensorValid = true;
  lastGoodMs = millis();
  setLedIndicators();
}

void runControlLogic() {
  const uint32_t now = millis();
  if (sensorValid && !sensorFresh()) invalidateSensor();

  if (pumpOn && (uint32_t)(now - pumpStartedMs) >= MAX_PUMP_MS) {
    latchTrip(RUNTIME_TRIP);
    return;
  }
  if (sensorValid && levelPct >= CRITICAL_PCT) {
    latchTrip(OVERFLOW_TRIP);
    return;
  }
  if (!sensorFresh() || tripReason != NO_TRIP) {
    stopPump();
    return;
  }
  if (mode != AUTO_MODE) return;

  // True hysteresis: once filling starts, stay on until HIGH threshold.
  if (pumpOn) {
    if (levelPct >= AUTO_OFF_PCT) stopPump();
  } else if (levelPct <= AUTO_ON_PCT) {
    startPump();
  }
}

const char* tripText() {
  switch (tripReason) {
    case OVERFLOW_TRIP: return "overflow";
    case RUNTIME_TRIP: return "runtime";
    default: return "";
  }
}

bool authorizeRequest() {
  // HTTP Basic Auth protects casual access, but HTTP itself is not encrypted.
  // Use only on trusted LAN/AP; never port-forward this device to the Internet.
  if (server.authenticate(WEB_USERNAME, WEB_PASSWORD)) return true;
  server.requestAuthentication();
  return false;
}

void sendApi() {
  if (!authorizeRequest()) return;
  String json;
  json.reserve(400);
  json += "{\"valid\":";
  json += (sensorValid ? "true" : "false");
  json += ",\"level\":";
  json += (sensorValid ? String(levelPct, 1) : String("null"));
  json += ",\"distance\":";
  json += (sensorValid ? String(distanceCm, 1) : String("null"));
  json += ",\"status\":\"";
  json += (!sensorValid ? "INVALID" : (levelPct <= 40 ? "LOW" : (levelPct >= 70 ? "HIGH" : "MEDIUM")));
  json += "\",\"pump\":";
  json += (pumpOn ? "true" : "false");
  json += ",\"mode\":\"";
  json += (mode == AUTO_MODE ? "auto" : "manual");
  json += "\",\"safety\":";
  json += (tripReason != NO_TRIP ? "true" : "false");
  json += ",\"reason\":\"";
  json += tripText();
  json += "\",\"onThreshold\":";
  json += String(AUTO_ON_PCT, 0);
  json += ",\"offThreshold\":";
  json += String(AUTO_OFF_PCT, 0);
  json += ",\"criticalThreshold\":";
  json += String(CRITICAL_PCT, 0);
  json += ",\"wifi\":";
  json += (WiFi.status() == WL_CONNECTED ? "true" : "false");
  json += ",\"ip\":\"";
  json += (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : WiFi.softAPIP().toString());
  json += "\",\"uptime\":";
  json += String(millis() / 1000UL);
  json += "}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=utf-8", json);
}

void sendError(int code, const char* message) {
  server.send(code, "text/plain; charset=utf-8", message);
}

void handleMode() {
  if (!authorizeRequest()) return;
  if (!server.hasArg("value")) { sendError(400, "Missing mode"); return; }
  String value = server.arg("value");
  if (value != "auto" && value != "manual") {
    sendError(400, "Invalid mode"); return;
  }
  Mode requested = (value == "auto") ? AUTO_MODE : MANUAL_MODE;
  if (requested != mode) stopPump();  // safe mode transition, no restart on same mode
  mode = requested;
  // NEVER clear tripReason here: a fault requires /reset.
  server.send(200, "text/plain", "Mode updated");
}

void handlePump() {
  if (!authorizeRequest()) return;
  if (mode != MANUAL_MODE) {
    sendError(409, "Switch to Manual mode first"); return;
  }
  String value = server.arg("value");
  if (value == "off") {
    stopPump();               // does NOT reset safety latch
    server.send(200, "text/plain", "Pump stopped");
    return;
  }
  if (value == "on") {
    if (!startPump()) {
      sendError(409, "Pump blocked: sensor invalid, water critical, or safety trip");
      return;
    }
    server.send(200, "text/plain", "Pump started");
    return;
  }
  sendError(400, "Invalid pump value");
}

void handleReset() {
  if (!authorizeRequest()) return;
  if (!sensorFresh() || !isfinite(levelPct) || levelPct >= CRITICAL_PCT) {
    sendError(409, "Cannot reset: valid safe water level required");
    return;
  }
  stopPump();
  tripReason = NO_TRIP;
  // Do NOT automatically start the pump in this handler; main loop evaluates it.
  server.send(200, "text/plain", "Safety trip reset");
}

void setup() {
  Serial.begin(115200);
  delay(100);
  // Establish relay's safe output latch BEFORE switching the pin to OUTPUT.
  digitalWrite(RELAY_PIN, RELAY_ACTIVE_LOW ? HIGH : LOW);
  pinMode(RELAY_PIN, OUTPUT);
  setPumpOutput(false);
  if (!(EMPTY_CM > FULL_CM && AUTO_ON_PCT < AUTO_OFF_PCT && AUTO_OFF_PCT < CRITICAL_PCT)) {
    Serial.println("FATAL: check tank calibration / water thresholds");
    while (true) delay(1000); // relay remains off
  }
  pinMode(TRIG_PIN, OUTPUT);
  digitalWrite(TRIG_PIN, LOW);
  pinMode(ECHO_PIN, INPUT);
  pinMode(RED_PIN, OUTPUT);
  pinMode(YELLOW_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  setLedIndicators();

  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false); // lower LAN latency at the cost of power
  bool apOK = WiFi.softAP(AP_SSID, AP_PASSWORD);
  if (strlen(WIFI_SSID) > 0) WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Fallback AP: "); Serial.println(apOK ? "OK" : "FAILED");
  Serial.print("AP address: "); Serial.println(WiFi.softAPIP());

  server.on("/", HTTP_GET, []() {
    if (!authorizeRequest()) return;
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=utf-8", PAGE);
  });
  server.on("/api", HTTP_GET, sendApi);
  server.on("/mode", HTTP_POST, handleMode);
  server.on("/pump", HTTP_POST, handlePump);
  server.on("/reset", HTTP_POST, handleReset);
  server.onNotFound([]() { sendError(404, "Not found"); });
  server.begin();
  Serial.println("HTTP server started");
}

void loop() {
  server.handleClient();
  doSensorStep();
  runControlLogic();

  // Non-blocking router reconnect; fallback AP remains locally accessible.
  bool stationConnected = WiFi.status() == WL_CONNECTED;
  if (stationConnected != stationWasConnected) {
    stationWasConnected = stationConnected;
    if (stationConnected) {
      Serial.print("Router address: "); Serial.println(WiFi.localIP());
    } else {
      Serial.println("Router disconnected; use fallback AP 192.168.4.1");
    }
  }
  uint32_t now = millis();
  if (WiFi.status() != WL_CONNECTED &&
      (uint32_t)(now - lastWifiTryMs) >= WIFI_RETRY_MS) {
    lastWifiTryMs = now;
    if (strlen(WIFI_SSID) > 0) WiFi.reconnect();
  }
  delay(1); // yield to Wi-Fi/FreeRTOS; sensor sampling remains ~90 ms
}
