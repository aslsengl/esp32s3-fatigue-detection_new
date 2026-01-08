#include <string.h>
#include <stdio.h>
#include "esp_log.h"
#include "esp_http_server.h"
#include "qtr_sensor.h"
#include "fatigue_detection.h"
#include "ml_fatigue_detection.h"

extern uint8_t get_detection_mode(void);
extern void set_detection_mode(uint8_t mode);
extern fatigue_level_t get_current_fatigue_level(void);
extern fatigue_level_t get_simple_fatigue_level(void);
extern ml_fatigue_level_t get_ml_fatigue_level(void);

static const char *TAG = "WEB_SERVER";

static const char index_html[] =
"<!DOCTYPE html><html><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
"<title>Fatigue Detection</title>"
"<style>"
"*{margin:0;padding:0;box-sizing:border-box}"
"body{font-family:Arial,sans-serif;background:#1a1a2e;color:#fff;padding:20px}"
".container{max-width:1200px;margin:0 auto}"
"h1{text-align:center;color:#00d4ff;margin-bottom:20px}"
".grid{display:grid;grid-template-columns:1fr 1fr;gap:20px;align-items:start}"
".road{background:#333;border-radius:10px;height:100%;min-height:800px;position:relative;overflow:hidden}"
".road-scroll{position:absolute;top:0;left:0;width:100%;height:200%;animation:roadScroll 1.5s linear infinite}"
"@keyframes roadScroll{0%{transform:translateY(-50%)}100%{transform:translateY(0)}}"
".center-line{position:absolute;left:50%;width:10px;height:100%;background:repeating-linear-gradient(180deg,#fff 0,#fff 40px,transparent 40px,transparent 80px);transform:translateX(-50%)}"
".lane{position:absolute;width:12px;height:100%;background:#fff}"
".lane.l{left:12%}.lane.r{right:12%}"
".car{position:absolute;width:80px;height:140px;left:50%;top:55%;transform:translateX(-50%);transition:left 0.3s ease-out;filter:drop-shadow(0 15px 30px rgba(0,0,0,0.6))}"
".car-body{width:100%;height:100%;background:linear-gradient(180deg,#1a1a1a 0%,#e74c3c 15%,#c0392b 85%,#1a1a1a 100%);border-radius:15px 15px 8px 8px;position:relative;box-shadow:inset 0 8px 20px rgba(255,255,255,0.2),inset 0 -8px 20px rgba(0,0,0,0.3)}"
".car-body::before{content:'';position:absolute;top:12px;left:8px;right:8px;height:30px;background:linear-gradient(180deg,rgba(100,200,255,0.8),rgba(50,150,200,0.4));border-radius:8px 8px 0 0}"
".headlight{position:absolute;bottom:8px;width:18px;height:10px;background:#ff0;border-radius:3px;box-shadow:0 0 15px #ff0}"
".headlight.l{left:10px}.headlight.r{right:10px}"
".car.warn .car-body{background:linear-gradient(180deg,#1a1a1a 0%,#ff4444 15%,#cc0000 85%,#1a1a1a 100%)}"
".alert{position:absolute;top:10px;left:50%;transform:translateX(-50%);color:#fff;padding:12px 25px;border-radius:8px;font-weight:bold;display:none;box-shadow:0 5px 20px rgba(0,0,0,0.4)}"
".alert.show{display:block}"
".alert.normal{background:#4CAF50}"
".alert.mild{background:#FFC107;color:#000}"
".alert.severe{background:#F44336}"
".panel{background:#16213e;padding:15px;border-radius:10px;margin-bottom:15px}"
".panel h3{color:#00d4ff;margin-bottom:10px}"
".row{display:flex;justify-content:space-between;padding:8px 0;border-bottom:1px solid #333}"
".row:last-child{border:none}"
".val{font-weight:bold}"
".val.danger{color:#F44336}"
".val.warn{color:#FFC107}"
".sensors{display:grid;grid-template-columns:repeat(4,1fr);gap:5px}"
".sensor{height:60px;background:#1a1a2e;border-radius:5px;position:relative}"
".sensor .fill{position:absolute;bottom:0;width:100%;background:#00d4ff;border-radius:5px}"
".sensor .num{position:absolute;top:2px;width:100%;text-align:center;font-size:10px}"
".progress{height:20px;background:#1a1a2e;border-radius:10px;overflow:hidden;margin:5px 0}"
".progress .bar{height:100%;transition:width 0.2s}"
".bar.green{background:#4CAF50}.bar.yellow{background:#FFC107}.bar.red{background:#F44336}"
".fatigue-row{display:flex;align-items:center;gap:10px;margin:10px 0}"
".fatigue-row .label{width:60px;font-size:12px}"
".fatigue-row .level{flex:1;height:25px;background:#1a1a2e;border-radius:5px;position:relative;overflow:hidden}"
".fatigue-row .fill{height:100%;border-radius:5px;transition:width 0.2s}"
".fatigue-row .text{position:absolute;right:5px;top:50%;transform:translateY(-50%);font-size:11px}"
".fatigue-row.active{border:2px solid #00d4ff;border-radius:8px;padding:5px}"
".btn{background:#667eea;color:#fff;border:none;padding:10px 20px;border-radius:5px;cursor:pointer;width:100%}"
".btn:disabled{opacity:0.5}"
".switch{display:flex;align-items:center;gap:10px;justify-content:center}"
".switch input{width:50px;height:25px}"
".mode-label{padding:5px 10px;border-radius:5px}"
".mode-label.active{background:#00d4ff;color:#000;font-weight:bold}"
"</style></head><body>"
"<div class='container'>"
"<h1>Driver Fatigue Detection</h1>"
"<div class='grid'>"
"<div class='road'><div class='road-scroll'><div class='center-line'></div><div class='lane l'></div><div class='lane r'></div></div><div class='car' id='car'><div class='car-body'><div class='headlight l'></div><div class='headlight r'></div></div></div><div class='alert' id='alert'>NO FATIGUE</div></div>"
"<div>"
"<div class='panel'><h3>Detection Results</h3>"
"<div class='fatigue-row' id='simpleRow'><span class='label'>SIMPLE:</span><div class='level'><div class='fill' id='simpleFill'></div><span class='text' id='simpleText'>NORMAL</span></div></div>"
"<div class='fatigue-row' id='mlRow'><span class='label'>ML:</span><div class='level'><div class='fill' id='mlFill'></div><span class='text' id='mlText'>NORMAL</span></div></div>"
"</div>"
"<div class='panel'><h3>Position</h3>"
"<div style='text-align:center;font-size:24px;font-weight:bold' id='posVal'>0.00</div>"
"<div class='row'><span>Rate:</span><span class='val' id='rateVal'>0.00/s</span></div>"
"<div class='row'><span>Drifts:</span><span class='val' id='driftVal'>0</span></div>"
"</div>"
"<div class='panel'><h3>Left Sensors</h3><div class='sensors' id='leftS'></div></div>"
"<div class='panel'><h3>Right Sensors</h3><div class='sensors' id='rightS'></div></div>"
"<div class='panel'><h3>Calibration</h3><button class='btn' id='calBtn'>Calibrate</button><div id='calStat' style='margin-top:10px;text-align:center'>Ready</div></div>"
"<div class='panel'><h3>Mode</h3><div class='switch'><span class='mode-label active' id='modeSimple'>SIMPLE</span><input type='checkbox' id='modeT'><span class='mode-label' id='modeML'>ML</span></div></div>"
"</div></div></div>"
"<script>"
"(function(){"
"var i,d;"
"for(i=0;i<4;i++){"
"d=document.createElement('div');d.className='sensor';d.innerHTML='<div class=\"fill\" id=\"lf'+i+'\"></div><div class=\"num\" id=\"lv'+i+'\">0</div>';document.getElementById('leftS').appendChild(d);"
"d=document.createElement('div');d.className='sensor';d.innerHTML='<div class=\"fill\" id=\"rf'+i+'\"></div><div class=\"num\" id=\"rv'+i+'\">0</div>';document.getElementById('rightS').appendChild(d);"
"}"
"document.getElementById('calBtn').onclick=function(){var b=this,s=document.getElementById('calStat');b.disabled=true;s.textContent='Calibrating...';fetch('/calibrate',{method:'POST'}).then(function(r){return r.json()}).then(function(j){s.textContent=j.success?'Started!':'Error';if(!j.success)b.disabled=false;else chk()}).catch(function(){s.textContent='Error';b.disabled=false})};"
"function chk(){fetch('/cal_status').then(function(r){return r.json()}).then(function(j){if(j.calibrating)setTimeout(chk,500);else{document.getElementById('calStat').textContent='Done: '+j.threshold;document.getElementById('calBtn').disabled=false}})}"
"document.getElementById('modeT').onchange=function(){var m=this.checked?1:0;fetch('/set_mode',{method:'POST',body:m.toString()});document.getElementById('modeSimple').className='mode-label'+(m==0?' active':'');document.getElementById('modeML').className='mode-label'+(m==1?' active':'');document.getElementById('simpleRow').className='fatigue-row'+(m==0?' active':'');document.getElementById('mlRow').className='fatigue-row'+(m==1?' active':'')};"
"document.getElementById('simpleRow').className='fatigue-row active';"
"var colors=['#4CAF50','#2196F3','#F44336'];"
"var names=['NORMAL DRIVING','LANE CHANGE','FATIGUE'];"
"function upd(){"
"fetch('/sensors').then(function(r){return r.json()}).then(function(j){"
"var f=j.features||{},fat=j.fatigue||0,rate=f.slalom_score||0,drifts=f.lane_departure_duration_ms||0;"
"var simple=j.simple_fatigue||0,ml=j.ml_fatigue||0;"
"var car=document.getElementById('car'),alert=document.getElementById('alert');"
"car.className=fat==2?'car warn':'car';"
"var la=j.left||[],ra=j.right||[],lav=0,rav=0;"
"for(var i=0;i<4;i++){var lv=la[i]||0,rv=ra[i]||0;document.getElementById('lf'+i).style.height=(lv/10)+'%';document.getElementById('lv'+i).textContent=lv;document.getElementById('rf'+i).style.height=(rv/10)+'%';document.getElementById('rv'+i).textContent=rv;lav+=lv;rav+=rv}"
"lav/=4;rav/=4;var pos=(rav-lav)/1000;car.style.left=(50+pos*25)+'%';"
"document.getElementById('posVal').textContent=pos.toFixed(2);document.getElementById('posVal').style.color=Math.abs(pos)>0.3?(fat==2?'#F44336':'#2196F3'):'#4CAF50';"
"document.getElementById('rateVal').textContent=rate.toFixed(2)+'/s';"
"document.getElementById('driftVal').textContent=drifts;document.getElementById('driftVal').className=drifts>0?'val danger':'val';"
"document.getElementById('simpleFill').style.width=((simple+1)*33)+'%';document.getElementById('simpleFill').style.background=colors[simple];document.getElementById('simpleText').textContent=names[simple];"
"document.getElementById('mlFill').style.width=((ml+1)*33)+'%';document.getElementById('mlFill').style.background=colors[ml];document.getElementById('mlText').textContent=names[ml];"
"var alertClass='alert show ';if(fat==0){alertClass+='normal';alert.textContent='NORMAL DRIVING'}else if(fat==1){alertClass+='mild';alert.textContent='LANE CHANGE'}else{alertClass+='severe';alert.textContent='FATIGUE'}alert.className=alertClass;"
"}).catch(function(){});"
"setTimeout(upd,200);"
"}"
"upd();"
"})();"
"</script></body></html>";

static httpd_handle_t server = NULL;

// Variables to store both predictions
static fatigue_level_t last_simple_fatigue = FATIGUE_LEVEL_NORMAL_DRIVING;
static ml_fatigue_level_t last_ml_fatigue = ML_FATIGUE_NORMAL_DRIVING;

void web_server_update_predictions(fatigue_level_t simple, ml_fatigue_level_t ml) {
    last_simple_fatigue = simple;
    last_ml_fatigue = ml;
}

static esp_err_t index_get_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, index_html, strlen(index_html));
    return ESP_OK;
}

static esp_err_t sensors_get_handler(httpd_req_t *req)
{
#if QTR_LEFT_SENSOR_ACTIVE
    uint16_t left[QTR_NUM_SENSORS_PER_ARRAY];
#else
    uint16_t left[1] = {0};
#endif
#if QTR_RIGHT_SENSOR_ACTIVE
    uint16_t right[QTR_NUM_SENSORS_PER_ARRAY];
#else
    uint16_t right[1] = {0};
#endif

    esp_err_t r = qtr_sensor_read_calibrated(
#if QTR_LEFT_SENSOR_ACTIVE
        left,
#else
        NULL,
#endif
#if QTR_RIGHT_SENSOR_ACTIVE
        right
#else
        NULL
#endif
    );
    if (r != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "sensor read failed");
        return ESP_FAIL;
    }

    fatigue_level_t fatigue_level = get_current_fatigue_level();
    fatigue_features_t features = fatigue_detection_get_features();
    uint8_t mode = get_detection_mode();

    // JSON with both simple and ML fatigue levels
    char buf[650];
    int len = snprintf(buf, sizeof(buf),
        "{\"left\":[%u,%u,%u,%u],\"right\":[%u,%u,%u,%u],\"fatigue\":%d,"
        "\"simple_fatigue\":%d,\"ml_fatigue\":%d,\"mode\":%d,"
        "\"features\":{\"outside\":%s,\"departure_side\":%d,\"lane_departure_count\":%d,\"lane_departure_duration_ms\":%lu,"
        "\"slalom_score\":%.2f,\"lane_crossing_count\":%d}}",
#if QTR_LEFT_SENSOR_ACTIVE
        left[0], left[1], left[2], left[3],
#else
        0, 0, 0, 0,
#endif
#if QTR_RIGHT_SENSOR_ACTIVE
        right[0], right[1], right[2], right[3],
#else
        0, 0, 0, 0,
#endif
        fatigue_level,
        last_simple_fatigue,
        last_ml_fatigue,
        mode,
        features.currently_outside_lane ? "true" : "false",
        features.departure_side,
        features.lane_departure_count,
        (unsigned long)features.lane_departure_duration_ms,
        features.slalom_score,
        features.lane_crossing_count
    );

    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, buf, len);
    return ESP_OK;
}

static esp_err_t sensors_raw_get_handler(httpd_req_t *req)
{
#if QTR_LEFT_SENSOR_ACTIVE
    uint16_t left[QTR_NUM_SENSORS_PER_ARRAY];
#else
    uint16_t left[1] = {0};
#endif
#if QTR_RIGHT_SENSOR_ACTIVE
    uint16_t right[QTR_NUM_SENSORS_PER_ARRAY];
#else
    uint16_t right[1] = {0};
#endif

    esp_err_t r = qtr_sensor_read_calibrated(
#if QTR_LEFT_SENSOR_ACTIVE
        left,
#else
        NULL,
#endif
#if QTR_RIGHT_SENSOR_ACTIVE
        right
#else
        NULL
#endif
    );
    if (r != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "sensor read failed");
        return ESP_FAIL;
    }

    fatigue_features_t features = fatigue_detection_get_features();
    fatigue_level_t fatigue_level = get_current_fatigue_level();

    char buf[200];
    uint32_t ts = xTaskGetTickCount() * portTICK_PERIOD_MS;
    int len = snprintf(buf, sizeof(buf),
        "%lu,%u,%u,%u,%u,%u,%u,%u,%u,%d,%lu,%.2f,%d,%d\n",
        (unsigned long)ts,
#if QTR_LEFT_SENSOR_ACTIVE
        left[0], left[1], left[2], left[3],
#else
        0, 0, 0, 0,
#endif
#if QTR_RIGHT_SENSOR_ACTIVE
        right[0], right[1], right[2], right[3],
#else
        0, 0, 0, 0,
#endif
        features.lane_departure_count,
        (unsigned long)features.lane_departure_duration_ms,
        features.slalom_score,
        features.lane_crossing_count,
        fatigue_level
    );

    httpd_resp_set_type(req, "text/plain");
    httpd_resp_send(req, buf, len);
    return ESP_OK;
}

static esp_err_t calibrate_post_handler(httpd_req_t *req)
{
    esp_err_t result = qtr_sensor_start_calibration_async();
    char resp[64];
    snprintf(resp, sizeof(resp), "{\"success\":%s}", result == ESP_OK ? "true" : "false");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, resp, strlen(resp));
    return ESP_OK;
}

static esp_err_t cal_status_get_handler(httpd_req_t *req)
{
    char resp[64];
    snprintf(resp, sizeof(resp), "{\"calibrating\":%s,\"threshold\":%u}",
             qtr_sensor_is_calibrating() ? "true" : "false", qtr_sensor_get_threshold());
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, resp, strlen(resp));
    return ESP_OK;
}

static esp_err_t set_mode_post_handler(httpd_req_t *req)
{
    char buf[8];
    int ret = httpd_req_recv(req, buf, sizeof(buf) - 1);
    if (ret > 0) { buf[ret] = 0; set_detection_mode(atoi(buf)); }
    httpd_resp_sendstr(req, "OK");
    return ESP_OK;
}

esp_err_t start_webserver(void)
{
    if (server) return ESP_OK;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    if (httpd_start(&server, &config) != ESP_OK) return ESP_FAIL;
    
    httpd_uri_t uris[] = {
        {"/", HTTP_GET, index_get_handler, NULL},
        {"/sensors", HTTP_GET, sensors_get_handler, NULL},
        {"/sensors_raw", HTTP_GET, sensors_raw_get_handler, NULL},
        {"/calibrate", HTTP_POST, calibrate_post_handler, NULL},
        {"/cal_status", HTTP_GET, cal_status_get_handler, NULL},
        {"/set_mode", HTTP_POST, set_mode_post_handler, NULL}
    };
    for (int i = 0; i < 6; i++) httpd_register_uri_handler(server, &uris[i]);
    ESP_LOGI(TAG, "Web server started");
    return ESP_OK;
}

esp_err_t stop_webserver(void)
{
    if (server) { httpd_stop(server); server = NULL; }
    return ESP_OK;
}