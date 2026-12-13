// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      adaptor_weather.c
//      Purpose :   RetroNET's weather (BAh 20h-22h), from open-meteo.com
//      Date :      13th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      As DJ Sures' NABU-LIB (RetroNET-IAControl.h) describes them :
//
//          20h days, part, units       177 bytes : a WeatherInfo
//          21h condition, background   32 bytes of pattern, 32 of colour : a 16x16 icon
//          22h save, location          status, then the place found (a length, then text)
//
//      The forecast comes from open-meteo.com (as the real adaptor's), for 8 days, in metric
//      ; imperial is worked out here. It is kept for 30 minutes. The location is a setting
//      (ADPSetWeatherLocation), or set by the NABU : a place ("Toronto", "Portland, ME"), or
//      "latitude,longitude". Until there is one, the status is 1 (not set up).
//
//      The icons are this emulator's own drawings : one colour per 8-pixel row of a tile, as
//      the TMS9918A allows.
//

#include "adaptor_local.h"
#include <time.h>
#include <math.h>

#define INFO_SIZE       (177)
#define KEEP_MS         (30 * 60 * 1000)

#define ST_OK           (0)
#define ST_NOT_SET      (1)
#define ST_NOT_FOUND    (2)
#define ST_UNAVAILABLE  (3)
#define ST_BAD_REQUEST  (4)

enum { C_UNKNOWN,C_CLEAR_DAY,C_CLEAR_NIGHT,C_PARTLY_DAY,C_PARTLY_NIGHT,C_CLOUDY,C_FOG,C_DRIZZLE,
       C_RAIN,C_HEAVY_RAIN,C_FREEZING_RAIN,C_SNOW,C_HEAVY_SNOW,C_THUNDER,C_WINDY,C_COUNT };

static char setting[64];                                                            // The setting's location
static char place[64];                                                              // The one in use
static char placeName[32];                                                          // As found
static double latitude,longitude;
static bool placeFound = false;
static JSONNODE *forecast = NULL;
static uint32_t forecastTime;

void ADPSetWeatherLocation(const char *location) {
    snprintf(setting,sizeof(setting),"%s",location);
}

const char *ADPGetWeatherLocation(void) {
    return setting;
}

// *******************************************************************************************
//
//                                    Finding the place
//
// *******************************************************************************************

static void _Escape(char *out,int size,const char *s) {
    int n = strlen(out);
    for (;*s != '\0' && n < size - 4;s++) {
        unsigned char c = *s;
        if (isalnum(c) || c == '-' || c == '.') out[n++] = c;
        else n += sprintf(out + n,"%%%02X",c);
    }
    out[n] = '\0';
}

static double _Number(JSONNODE *n) {
    return (n == NULL || n->text == NULL) ? 0 : atof(n->text);
}

static bool _Contains(const char *s,const char *part) {                              // Case ignored.
    int n = strlen(part);
    for (;*s != '\0';s++) if (strncasecmp(s,part,n) == 0) return true;
    return false;
}

/**
 * @brief      Find a place.
 *
 * @return     A status.
 */
static int _Find(const char *location) {
    if (strcmp(location,place) == 0 && placeFound) return ST_OK;
    placeFound = false;
    JSONFree(forecast);forecast = NULL;
    snprintf(place,sizeof(place),"%s",location);
    if (*location == '\0') return ST_NOT_SET;
    double a,b;
    char rest[8];
    if (sscanf(location,"%lf ,%lf%1s",&a,&b,rest) == 2) {                           // latitude,longitude
        latitude = a;longitude = b;
        snprintf(placeName,sizeof(placeName),"%.2f,%.2f",a,b);
        placeFound = true;
        return ST_OK;
    }
    char name[64],*qualifier;                                                       // "Portland, ME"
    snprintf(name,sizeof(name),"%s",location);
    qualifier = strchr(name,',');
    if (qualifier != NULL) {
        *qualifier++ = '\0';
        while (*qualifier == ' ') qualifier++;
    }
    char url[200] = "https://geocoding-api.open-meteo.com/v1/search?count=10&name=";
    _Escape(url,sizeof(url),name);
    uint8_t *data;uint32_t size;
    if (!ADPHttpGet(url,&data,&size)) return ST_UNAVAILABLE;
    uint8_t *text = realloc(data,size + 1);
    if (text == NULL) { free(data);return ST_UNAVAILABLE; }
    text[size] = '\0';
    JSONNODE *root = JSONParse((char *)text);
    free(text);
    JSONNODE *results = JSONGet(root,"results"),*best = NULL;
    for (JSONNODE *r = results == NULL ? NULL : results->child;r != NULL && best == NULL;r = r->next) {
        if (qualifier == NULL || *qualifier == '\0' || _Contains(JSONText(r,"admin1"),qualifier) ||
                _Contains(JSONText(r,"country"),qualifier) || strcasecmp(JSONText(r,"country_code"),qualifier) == 0) best = r;
    }
    if (best == NULL && results != NULL && qualifier != NULL && strlen(qualifier) == 2) {
        best = results->child;                                                      // (A US state code, say.)
    }
    if (best != NULL) {
        latitude = _Number(JSONGet(best,"latitude"));longitude = _Number(JSONGet(best,"longitude"));
        const char *region = JSONText(best,"admin1");
        snprintf(placeName,sizeof(placeName),"%s, %s",JSONText(best,"name"),*region != '\0' ? region : JSONText(best,"country"));
        placeFound = true;
        LOG("Adaptor : weather for %s (%.2f,%.2f)",placeName,latitude,longitude);
    }
    JSONFree(root);
    return placeFound ? ST_OK : ST_NOT_FOUND;
}

// *******************************************************************************************
//
//                                      The forecast
//
// *******************************************************************************************

static int _Forecast(void) {
    if (forecast != NULL && COMClock() - forecastTime < KEEP_MS) return ST_OK;
    JSONFree(forecast);forecast = NULL;
    char url[640];
    snprintf(url,sizeof(url),"https://api.open-meteo.com/v1/forecast?latitude=%.4f&longitude=%.4f"
        "&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,weather_code,wind_speed_10m,wind_direction_10m"
        "&hourly=temperature_2m,relative_humidity_2m,apparent_temperature,precipitation_probability,precipitation,"
        "weather_code,wind_speed_10m,wind_direction_10m,uv_index,is_day"
        "&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset,precipitation_sum,"
        "precipitation_probability_max,wind_speed_10m_max,wind_direction_10m_dominant,uv_index_max"
        "&timezone=auto&forecast_days=8",latitude,longitude);
    uint8_t *data;uint32_t size;
    if (!ADPHttpGet(url,&data,&size)) return ST_UNAVAILABLE;
    uint8_t *text = realloc(data,size + 1);
    if (text == NULL) { free(data);return ST_UNAVAILABLE; }
    text[size] = '\0';
    forecast = JSONParse((char *)text);
    free(text);
    if (JSONGet(forecast,"hourly") == NULL) { JSONFree(forecast);forecast = NULL;return ST_UNAVAILABLE; }
    forecastTime = COMClock();
    return ST_OK;
}

static JSONNODE *_Item(const char *group,const char *name,int n) {                  // An array's n'th value.
    JSONNODE *a = JSONGet(JSONGet(forecast,group),name);
    for (JSONNODE *c = (a == NULL) ? NULL : a->child;c != NULL;c = c->next) if (n-- == 0) return c;
    return NULL;
}

static double _Value(const char *group,const char *name,int n) {
    return _Number(_Item(group,name,n));
}

// *******************************************************************************************
//
//                                       Conditions
//
// *******************************************************************************************

static int _Condition(int wmo,bool day,double wind) {
    int c;
    switch (wmo) {
        case 0: c = day ? C_CLEAR_DAY : C_CLEAR_NIGHT;break;
        case 1: case 2: c = day ? C_PARTLY_DAY : C_PARTLY_NIGHT;break;
        case 3: c = C_CLOUDY;break;
        case 45: case 48: c = C_FOG;break;
        case 51: case 53: case 55: c = C_DRIZZLE;break;
        case 56: case 57: case 66: case 67: c = C_FREEZING_RAIN;break;
        case 61: case 63: case 80: case 81: c = C_RAIN;break;
        case 65: case 82: c = C_HEAVY_RAIN;break;
        case 71: case 73: case 77: case 85: c = C_SNOW;break;
        case 75: case 86: c = C_HEAVY_SNOW;break;
        case 95: case 96: case 99: c = C_THUNDER;break;
        default: c = C_UNKNOWN;break;
    }
    if (wind >= 40 && c >= C_CLEAR_DAY && c <= C_CLOUDY) c = C_WINDY;
    return c;
}

static const char *_ConditionText(int wmo) {
    switch (wmo) {
        case 0: return "Clear";
        case 1: return "Mainly clear";
        case 2: return "Partly cloudy";
        case 3: return "Overcast";
        case 45: return "Fog";
        case 48: return "Freezing fog";
        case 51: return "Light drizzle";
        case 53: return "Drizzle";
        case 55: return "Heavy drizzle";
        case 56: case 57: return "Freezing drizzle";
        case 61: return "Light rain";
        case 63: return "Rain";
        case 65: return "Heavy rain";
        case 66: case 67: return "Freezing rain";
        case 71: return "Light snow";
        case 73: return "Snow";
        case 75: return "Heavy snow";
        case 77: return "Snow grains";
        case 80: return "Light showers";
        case 81: return "Showers";
        case 82: return "Heavy showers";
        case 85: return "Snow showers";
        case 86: return "Heavy snow showers";
        case 95: return "Thunderstorm";
        case 96: case 99: return "Thunderstorm, hail";
    }
    return "Unknown";
}

static const char *_Compass(int degrees) {
    static const char *points[16] = { "N","NNE","NE","ENE","E","ESE","SE","SSE","S","SSW","SW","WSW","W","WNW","NW","NNW" };
    return points[((degrees % 360 + 360) % 360 * 2 + 22) / 45 % 16];
}

// *******************************************************************************************
//
//                                     The WeatherInfo
//
// *******************************************************************************************

static void _Put16(uint8_t *b,int offset,int v) { b[offset] = v & 0xFF;b[offset+1] = (v >> 8) & 0xFF; }

static void _PutText(uint8_t *b,int offset,int size,const char *s) {             // Cut short, '\0' ended.
    int n = strlen(s);
    if (n > size - 1) n = size - 1;
    memcpy(b + offset,s,n);b[offset + n] = '\0';
}

static int _HourMinute(const char *iso,int *minute) {                               // "2026-12-13T07:42"
    const char *t = strchr(iso,'T');
    *minute = (t == NULL) ? 0 : atoi(t + 4);
    return (t == NULL) ? 0 : atoi(t + 1);
}

/**
 * @brief      Fill a WeatherInfo.
 */
static int _Info(uint8_t *b,int days,int part,int units) {
    static const char *dayNames[] = { "Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday" };
    static const char *partNames[] = { "","morning","afternoon","evening","overnight" };
    if (days > 6 || part > 5) return ST_BAD_REQUEST;
    int status = _Find(place[0] != '\0' ? place : setting);
    if (status == ST_OK) status = _Forecast();
    if (status != ST_OK) return status;
    if (part == 5) days = 0;

    double temperature = 0,high = -1000,low = 1000,feels = 0,humidity = 0,chance = 0,amount = 0,wind = 0,direction = 0,uv = 0;
    int wmo = 0,isDay = 1;
    if (part == 5) {                                                                // Now
        temperature = _Number(JSONGet(JSONGet(forecast,"current"),"temperature_2m"));
        feels = _Number(JSONGet(JSONGet(forecast,"current"),"apparent_temperature"));
        humidity = _Number(JSONGet(JSONGet(forecast,"current"),"relative_humidity_2m"));
        wind = _Number(JSONGet(JSONGet(forecast,"current"),"wind_speed_10m"));
        direction = _Number(JSONGet(JSONGet(forecast,"current"),"wind_direction_10m"));
        wmo = (int)_Number(JSONGet(JSONGet(forecast,"current"),"weather_code"));
        isDay = (int)_Number(JSONGet(JSONGet(forecast,"current"),"is_day"));
        high = _Value("daily","temperature_2m_max",0);low = _Value("daily","temperature_2m_min",0);
        chance = _Value("daily","precipitation_probability_max",0);amount = _Value("daily","precipitation_sum",0);
        uv = isDay ? _Value("daily","uv_index_max",0) : 0;
    } else {                                                                        // Hours of a day
        int first = days * 24,last = first + 23;
        if (part >= 1 && part <= 3) { first += part * 6;last = first + 5; }
        if (part == 4) { first += 24;last = first + 5; }
        int count = last - first + 1;
        for (int h = first;h <= last;h++) {
            double t = _Value("hourly","temperature_2m",h);
            temperature += t / count;
            feels += _Value("hourly","apparent_temperature",h) / count;
            humidity += _Value("hourly","relative_humidity_2m",h) / count;
            if (t > high) high = t;
            if (t < low) low = t;
            chance = fmax(chance,_Value("hourly","precipitation_probability",h));
            amount += _Value("hourly","precipitation",h);
            wind = fmax(wind,_Value("hourly","wind_speed_10m",h));
            uv = fmax(uv,_Value("hourly","uv_index",h));
            int code = (int)_Value("hourly","weather_code",h);
            if (code > wmo) wmo = code;                                             // The worst of them.
        }
        direction = _Value("hourly","wind_direction_10m",(first + last) / 2);
        isDay = (int)_Value("hourly","is_day",(first + last) / 2);
        if (part == 0) {                                                            // The whole day
            high = _Value("daily","temperature_2m_max",days);low = _Value("daily","temperature_2m_min",days);
            wmo = (int)_Value("daily","weather_code",days);
            chance = _Value("daily","precipitation_probability_max",days);
            amount = _Value("daily","precipitation_sum",days);
            direction = _Value("daily","wind_direction_10m_dominant",days);
            isDay = 1;
        }
    }
    bool imperial = (units == 2);
    if (imperial) {
        temperature = temperature * 9 / 5 + 32;high = high * 9 / 5 + 32;
        low = low * 9 / 5 + 32;feels = feels * 9 / 5 + 32;
        wind = wind / 1.609344;
    }
    int precipitation = (int)lround(imperial ? amount / 25.4 * 100 : amount * 10);

    b[0] = ST_OK;
    b[1] = _Condition(wmo,isDay != 0,imperial ? wind * 1.609344 : wind);
    b[2] = wmo;b[3] = imperial ? 1 : 0;
    _Put16(b,4,(int)lround(temperature));_Put16(b,6,(int)lround(high));
    _Put16(b,8,(int)lround(low));_Put16(b,10,(int)lround(feels));
    b[12] = (int)lround(humidity);b[13] = (int)lround(chance);
    _Put16(b,14,precipitation);_Put16(b,16,(int)lround(wind));_Put16(b,18,(int)lround(direction));
    b[20] = (int)lround(uv);b[21] = isDay ? 1 : 0;
    int minute;
    JSONNODE *n = _Item("daily","sunrise",days);
    b[22] = _HourMinute(n == NULL || n->text == NULL ? "" : n->text,&minute);b[23] = minute;
    n = _Item("daily","sunset",days);
    b[24] = _HourMinute(n == NULL || n->text == NULL ? "" : n->text,&minute);b[25] = minute;
    n = _Item("daily","time",days);                                                 // "2026-12-13"
    int y = 2026,m = 1,d = 1;
    if (n != NULL && n->text != NULL) sscanf(n->text,"%d-%d-%d",&y,&m,&d);
    struct tm t;
    memset(&t,0,sizeof(t));t.tm_year = y - 1900;t.tm_mon = m - 1;t.tm_mday = d;t.tm_hour = 12;
    mktime(&t);
    b[26] = m;b[27] = d;b[28] = t.tm_wday;
    _PutText(b,29,4,_Compass((int)direction));
    _PutText(b,33,24,_ConditionText(wmo));
    char period[32];
    if (part == 5) strcpy(period,"Now");
    else if (days == 0) snprintf(period,sizeof(period),"%s",part == 0 ? "Today" : part == 4 ? "Tonight" : part == 1 ? "This morning" :
                                                             part == 2 ? "This afternoon" : "This evening");
    else snprintf(period,sizeof(period),"%s%s%s",days == 1 ? "Tomorrow" : dayNames[t.tm_wday],part == 0 ? "" : " ",partNames[part]);
    _PutText(b,57,24,period);
    _PutText(b,81,32,placeName);
    char summary[96];
    snprintf(summary,sizeof(summary),"%s. High %d%c, low %d%c. Precip %d%%. Wind %d %s %s.",_ConditionText(wmo),
                (int)lround(high),imperial ? 'F' : 'C',(int)lround(low),imperial ? 'F' : 'C',(int)lround(chance),
                (int)lround(wind),imperial ? "mph" : "km/h",_Compass((int)direction));
    _PutText(b,113,64,summary);
    return ST_OK;
}

// *******************************************************************************************
//
//                                         Icons
//
// *******************************************************************************************
//
//      16x16, a letter a colour : Y yellow, W white, G grey, B blue, C cyan, M the moon
//      (light yellow), R red. Each 8-pixel row of a tile takes the colour of its first letter.
//
static const char *icons[C_COUNT][16] = {
    { "                ","     WWWWWW     ","    WW    WW    ","          WW    ","         WW     ","        WW      ",
      "       WW       ","       WW       ","       WW       ","                ","       WW       ","       WW       ",
      "                ","                ","                ","                " },                           // Unknown
    { "       YY       ","  Y    YY    Y  ","   Y        Y   ","      YYYY      ","     YYYYYY     ","    YYYYYYYY    ",
      "YY  YYYYYYYY  YY","YY  YYYYYYYY  YY","    YYYYYYYY    ","    YYYYYYYY    ","     YYYYYY     ","      YYYY      ",
      "   Y        Y   ","  Y    YY    Y  ","       YY       ","                " },                           // Clear day
    { "      MMMM      ","    MMMM        ","   MMMM         ","  MMMM          ","  MMM           "," MMMM           ",
      " MMMM           "," MMMM           "," MMMM           "," MMMMM          ","  MMMMM      M  ","  MMMMMMM  MMM  ",
      "   MMMMMMMMMMM  ","    MMMMMMMMM   ","      MMMMM     ","                " },                           // Clear night
    { "  Y  YY         ","   YYYYYY       ","  YYYYYYYY      ","YYYYYYYYYY      ","  YYYYYYYY      ","  YYYYYY WWWW   ",
      "   Y  WWWWWWWW  ","     WWWWWWWWWW ","    WWWWWWWWWWWW","   WWWWWWWWWWWWW","   WWWWWWWWWWWWW","    WWWWWWWWWWW ",
      "                ","                ","                ","                " },                           // Partly day
    { "    MMMM        ","   MMM          ","  MMM           ","  MMM           ","  MMMM          ","   MMMMMM WWWW  ",
      "     MM WWWWWWW ","     WWWWWWWWWW ","    WWWWWWWWWWWW","   WWWWWWWWWWWWW","   WWWWWWWWWWWWW","    WWWWWWWWWWW ",
      "                ","                ","                ","                " },                           // Partly night
    { "                ","                ","      WWWW      ","    WWWWWWWW    ","   WWWWWWWWWWW  ","  WWWWWWWWWWWWW ",
      " GGGGGGGGGGGGGGG","GGGGGGGGGGGGGGGG","GGGGGGGGGGGGGGGG"," GGGGGGGGGGGGGG ","  GGGGGGGGGGGG  ","                ",
      "                ","                ","                ","                " },                           // Cloudy
    { "                ","                ","  GGGGGGGGGGGG  ","                ","GGGGGGGGGGGGGGGG","                ",
      "  GGGGGGGGGGGG  ","                ","GGGGGGGGGGGGGGGG","                ","  GGGGGGGGGGGG  ","                ",
      "GGGGGGGGGGGGGGGG","                ","                ","                " },                           // Fog
    { "      WWWW      ","    WWWWWWWW    ","  WWWWWWWWWWWW  "," WWWWWWWWWWWWWW ","WWWWWWWWWWWWWWWW"," WWWWWWWWWWWWWW ",
      "                ","  C    C    C   ","                ","    C    C    C ","                ","  C    C    C   ",
      "                ","                ","                ","                " },                           // Drizzle
    { "      GGGG      ","    GGGGGGGG    ","  GGGGGGGGGGGG  "," GGGGGGGGGGGGGG ","GGGGGGGGGGGGGGGG"," GGGGGGGGGGGGGG ",
      "                ","  B   B   B   B ","  B   B   B   B "," B   B   B   B  "," B   B   B   B  ","B   B   B   B   ",
      "B   B   B   B   ","                ","                ","                " },                           // Rain
    { "      GGGG      ","    GGGGGGGG    ","  GGGGGGGGGGGG  "," GGGGGGGGGGGGGG ","GGGGGGGGGGGGGGGG"," GGGGGGGGGGGGGG ",
      "  B B B B B B B ","  B B B B B B B "," B B B B B B B  "," B B B B B B B  ","B B B B B B B   ","B B B B B B B   ",
      " B B B B B B B  "," B B B B B B B  ","                ","                " },                           // Heavy rain
    { "      GGGG      ","    GGGGGGGG    ","  GGGGGGGGGGGG  "," GGGGGGGGGGGGGG ","GGGGGGGGGGGGGGGG"," GGGGGGGGGGGGGG ",
      "                ","  C   W   C   W ","  C   W   C   W "," C   W   C   W  ","                ","W   C   W   C   ",
      "W   C   W   C   ","                ","                ","                " },                           // Freezing rain
    { "      GGGG      ","    GGGGGGGG    ","  GGGGGGGGGGGG  "," GGGGGGGGGGGGGG ","GGGGGGGGGGGGGGGG"," GGGGGGGGGGGGGG ",
      "                ","  W     W     W "," WWW   WWW   WWW","  W     W     W ","                ","    W     W     ",
      "   WWW   WWW    ","    W     W     ","                ","                " },                           // Snow
    { "      GGGG      ","    GGGGGGGG    ","  GGGGGGGGGGGG  "," GGGGGGGGGGGGGG ","GGGGGGGGGGGGGGGG","                ",
      " W  W  W  W  W  ","WWW WWW WWW WWW "," W  W  W  W  W  ","   W  W  W  W  W","  WWW WWW WWW WWW","   W  W  W  W  W",
      " W  W  W  W  W  ","WWW WWW WWW WWW "," W  W  W  W  W  ","                " },                           // Heavy snow
    { "      GGGG      ","    GGGGGGGG    ","  GGGGGGGGGGGG  "," GGGGGGGGGGGGGG ","GGGGGGGGGGGGGGGG"," GGGGGGGGGGGGGG ",
      "       YYYY     ","      YYYY      ","     YYYY       ","    YYYYYYYY    ","       YYYY     ","      YYY       ",
      "     YY         ","    Y           ","                ","                " },                           // Thunder
    { "                ","WWWWWWWWWWW     ","           W    ","            W   ","           W    "," WWWWWWWWWW     ",
      "                ","WWWWWWWWWWWWWW  ","              W ","               W","              W ","WWWWWWWWWWWWW   ",
      "                ","   WWWWWWW      ","          W     ","         W      " },                           // Windy
};

static uint8_t _Colour(char c) {
    switch (c) {
        case 'Y': return 11;case 'W': return 15;case 'G': return 14;case 'B': return 5;
        case 'C': return 7;case 'M': return 10;case 'R': return 8;
    }
    return 15;
}

static void _Icon(int condition,uint8_t background,uint8_t *pattern,uint8_t *colour) {
    if (condition >= C_COUNT) condition = C_UNKNOWN;
    for (int tile = 0;tile < 4;tile++) {                                            // 0 2 / 1 3
        int x0 = (tile >= 2) ? 8 : 0,y0 = (tile & 1) ? 8 : 0;
        for (int row = 0;row < 8;row++) {
            const char *line = icons[condition][y0 + row] + x0;
            uint8_t bits = 0,ink = 15;
            bool inked = false;
            for (int x = 0;x < 8;x++) {
                if (line[x] != ' ') {
                    bits |= 0x80 >> x;
                    if (!inked) { ink = _Colour(line[x]);inked = true; }
                }
            }
            pattern[tile * 8 + row] = bits;
            colour[tile * 8 + row] = (ink << 4) | (background & 15);
        }
    }
}

// *******************************************************************************************
//
//                                       The commands
//
// *******************************************************************************************

/**
 * @brief      BAh 20h-22h.
 *
 * @return     false if it is not one of them.
 */
bool ADPWeatherCommand(uint8_t sub) {
    uint8_t info[INFO_SIZE],pattern[32],colour[32];
    switch (sub) {
        case 0x20: {
            uint8_t days = ADPGet(),part = ADPGet(),units = ADPGet();
            memset(info,0,sizeof(info));
            int status = _Info(info,days,part,units);
            if (status != ST_OK) { memset(info,0,sizeof(info));info[0] = status; }
            ADPSendBlock(info,sizeof(info));
            break;
        }
        case 0x21: {
            uint8_t condition = ADPGet(),background = ADPGet();
            _Icon(condition,background,pattern,colour);
            ADPSendBlock(pattern,32);ADPSendBlock(colour,32);
            break;
        }
        case 0x22: {
            char location[64];
            bool save = ADPGet() != 0;
            ADPGetString(location,sizeof(location));
            int status;
            if (location[0] == '\0') {                                              // Back to the setting.
                place[0] = '\0';placeFound = false;
                status = _Find(setting);
            } else {
                char old[64];
                strcpy(old,place);
                status = _Find(location);
                if (status != ST_OK) _Find(old);                                    // (Left as it was.)
                else if (save) { ADPSetWeatherLocation(location);ADPSettingsChanged(); }
            }
            ADPSend(status);
            ADPSendString(status == ST_OK ? placeName : "",31);
            break;
        }
        default:
            return false;
    }
    return true;
}
