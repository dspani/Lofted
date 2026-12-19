#pragma once
#include <Arduino.h>
#include <stdint.h>

struct WeatherData {
    bool  valid     = false;
    float tempC     = 0.0f;
    float highC     = 0.0f;
    float lowC      = 0.0f;
    int   wmoCode   = 0;
    bool  isDay     = true;
    char  city[32]  = "";
    uint32_t updatedMs = 0;

    static const char *conditionText(int wmo);
};

class WeatherService {
public:
    void setCustomLocation(float lat, float lon, const char *city);
    bool geocodeAndSetLocation(const char *query, float &outLat, float &outLon, char *outCity, size_t cityLen);
    void loop(bool wifiConnected);
    void forceRefresh() { _lastFetchMs = 0; _lastAttemptMs = 0; }
    const WeatherData &data() const { return _data; }

private:
    WeatherData _data;
    bool        _hasGeo = false;
    float       _lat = 0.0f;
    float       _lon = 0.0f;
    uint32_t    _lastFetchMs = 0;
    uint32_t    _lastAttemptMs = 0;

    bool fetchGeoByIp();
    bool fetchOpenMeteo();

    static String urlEncode(const char *s);
    static bool extractJsonFloat(const String &json, const char *key, float &out);
    static bool extractJsonInt(const String &json, const char *key, int &out);
    static bool extractJsonString(const String &json, const char *key, char *out, size_t n);
    static bool extractJsonArrayFirstFloat(const String &json, const char *key, float &out);
};
