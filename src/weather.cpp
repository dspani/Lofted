#include "weather.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

const char *WeatherData::conditionText(int wmo) {
    if (wmo == 0) return "Clear";
    if (wmo <= 2) return "Partly Cloudy";
    if (wmo == 3) return "Overcast";
    if (wmo == 45 || wmo == 48) return "Foggy";
    if (wmo >= 51 && wmo <= 57) return "Drizzle";
    if (wmo >= 61 && wmo <= 67) return "Rain";
    if (wmo >= 71 && wmo <= 77) return "Snow";
    if (wmo >= 80 && wmo <= 82) return "Showers";
    if (wmo >= 85 && wmo <= 86) return "Snow Showers";
    if (wmo >= 95) return "Thunderstorm";
    return "Cloudy";
}

String WeatherService::urlEncode(const char *s) {
    String out;
    while (*s) {
        char c = *s++;
        if (isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.') {
            out += c;
        } else if (c == ' ') {
            out += "%20";
        } else {
            char buf[4];
            snprintf(buf, sizeof(buf), "%%%02X", (unsigned char)c);
            out += buf;
        }
    }
    return out;
}

bool WeatherService::extractJsonFloat(const String &json, const char *key, float &out) {
    String pat = String("\"") + key + "\":";
    int idx = json.indexOf(pat);
    if (idx < 0) return false;
    idx += pat.length();
    while (idx < (int)json.length() && (json[idx] == ' ' || json[idx] == '\t')) idx++;
    int end = idx;
    while (end < (int)json.length() && (isDigit(json[end]) || json[end] == '-' || json[end] == '.')) end++;
    if (end == idx) return false;
    out = json.substring(idx, end).toFloat();
    return true;
}

bool WeatherService::extractJsonInt(const String &json, const char *key, int &out) {
    float f = 0;
    if (!extractJsonFloat(json, key, f)) return false;
    out = static_cast<int>(roundf(f));
    return true;
}

bool WeatherService::extractJsonString(const String &json, const char *key, char *out, size_t n) {
    String pat = String("\"") + key + "\":\"";
    int idx = json.indexOf(pat);
    if (idx < 0) return false;
    idx += pat.length();
    int end = json.indexOf('"', idx);
    if (end < 0) return false;
    strlcpy(out, json.substring(idx, end).c_str(), n);
    return true;
}

bool WeatherService::extractJsonArrayFirstFloat(const String &json, const char *key, float &out) {
    String pat = String("\"") + key + "\":[";
    int idx = json.indexOf(pat);
    if (idx < 0) return false;
    idx += pat.length();
    int end = idx;
    while (end < (int)json.length() && (isDigit(json[end]) || json[end] == '-' || json[end] == '.')) end++;
    if (end == idx) return false;
    out = json.substring(idx, end).toFloat();
    return true;
}

void WeatherService::setCustomLocation(float lat, float lon, const char *city) {
    _lat = lat;
    _lon = lon;
    _hasGeo = true;
    if (city && city[0]) {
        strlcpy(_data.city, city, sizeof(_data.city));
    }
    forceRefresh();
}

bool WeatherService::geocodeAndSetLocation(const char *query, float &outLat, float &outLon,
                                           char *outCity, size_t cityLen) {
    if (!query || !query[0]) return false;

    String url = "https://geocoding-api.open-meteo.com/v1/search?name=" +
                 urlEncode(query) + "&count=1&language=en&format=json";
    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(7000);
    if (!http.begin(client, url)) return false;
    int code = http.GET();
    if (code != 200) {
        http.end();
        return false;
    }
    String body = http.getString();
    http.end();

    int resIdx = body.indexOf("\"results\":[");
    if (resIdx < 0) return false;
    String part = body.substring(resIdx);

    float lat = 0, lon = 0;
    if (!extractJsonFloat(part, "latitude", lat) || !extractJsonFloat(part, "longitude", lon)) {
        return false;
    }
    char name[32] = "";
    extractJsonString(part, "name", name, sizeof(name));
    if (!name[0]) strlcpy(name, query, sizeof(name));

    outLat = lat;
    outLon = lon;
    strlcpy(outCity, name, cityLen);
    setCustomLocation(lat, lon, name);
    fetchOpenMeteo();
    _lastFetchMs = millis();
    Serial.printf("[WX] Custom location set: %s (%.4f, %.4f)\n", name, lat, lon);
    return true;
}

bool WeatherService::fetchGeoByIp() {
    HTTPClient http;
    http.setTimeout(5000);
    if (!http.begin("http://ip-api.com/json/?fields=status,city,lat,lon")) return false;
    int code = http.GET();
    if (code != 200) {
        http.end();
        return false;
    }
    String body = http.getString();
    http.end();

    float lat = 0, lon = 0;
    if (!extractJsonFloat(body, "lat", lat) || !extractJsonFloat(body, "lon", lon)) return false;
    _lat = lat;
    _lon = lon;
    extractJsonString(body, "city", _data.city, sizeof(_data.city));
    _hasGeo = true;
    Serial.printf("[WX] IP Geo: %s (%.3f, %.3f)\n", _data.city, _lat, _lon);
    return true;
}

bool WeatherService::fetchOpenMeteo() {
    char url[240];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&current=temperature_2m,is_day,weather_code"
             "&daily=temperature_2m_max,temperature_2m_min"
             "&forecast_days=1&timezone=auto",
             _lat, _lon);

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;
    http.setTimeout(7000);
    if (!http.begin(client, url)) return false;
    int code = http.GET();
    if (code != 200) {
        Serial.printf("[WX] Open-Meteo HTTP %d\n", code);
        http.end();
        return false;
    }
    String body = http.getString();
    http.end();

    int curIdx = body.indexOf("\"current\":{");
    if (curIdx < 0) return false;
    String curPart = body.substring(curIdx);

    float tempC = 0;
    int wmo = 0, isDay = 1;
    if (!extractJsonFloat(curPart, "temperature_2m", tempC)) return false;
    extractJsonInt(curPart, "weather_code", wmo);
    extractJsonInt(curPart, "is_day", isDay);

    float hi = tempC, lo = tempC;
    int dailyIdx = body.indexOf("\"daily\":{");
    if (dailyIdx >= 0) {
        String dailyPart = body.substring(dailyIdx);
        extractJsonArrayFirstFloat(dailyPart, "temperature_2m_max", hi);
        extractJsonArrayFirstFloat(dailyPart, "temperature_2m_min", lo);
    }

    _data.tempC     = tempC;
    _data.highC     = hi;
    _data.lowC      = lo;
    _data.wmoCode   = wmo;
    _data.isDay     = (isDay != 0);
    _data.valid     = true;
    _data.updatedMs = millis();

    Serial.printf("[WX] Updated (%s): %.1fC (H:%.1f L:%.1f) WMO=%d (%s)\n",
                  _data.city, _data.tempC, _data.highC, _data.lowC, _data.wmoCode,
                  WeatherData::conditionText(_data.wmoCode));
    return true;
}

void WeatherService::loop(bool wifiConnected) {
    if (!wifiConnected) return;
    uint32_t now = millis();

    bool needRefresh = (_lastFetchMs == 0) || (now - _lastFetchMs >= 15UL * 60UL * 1000UL);
    if (!needRefresh) return;
    if (_lastAttemptMs != 0 && (now - _lastAttemptMs < 60000UL)) return;

    _lastAttemptMs = now;
    if (!_hasGeo && !fetchGeoByIp()) return;
    if (fetchOpenMeteo()) {
        _lastFetchMs = now;
    }
}
