// WEATHER: the texts, the conditions and the cities to add.
// The task: included by app_weather.c; the drawing of the app task reads the tables.
// The memory: constant tables in the app file.

// the conditions (the WMO codes of Open-Meteo) and their icons
enum {
    IC_SUN,
    IC_MOON,
    IC_FEW_D,
    IC_FEW_N,
    IC_PART_D,
    IC_PART_N,
    IC_CLOUD,
    IC_FOG,
    IC_DRIZZLE,
    IC_RAIN,
    IC_HEAVY,
    IC_SHOWER_D,
    IC_SHOWER_N,
    IC_SNOW,
    IC_SLEET,
    IC_THUNDER,
    IC_N
};
// the sky of a condition: the look of the live sky
enum {
    SK_CLEAR,
    SK_FEW,
    SK_PART,
    SK_CLOUD,
    SK_FOG,
    SK_DRIZZLE,
    SK_RAIN,
    SK_HEAVY,
    SK_SNOW,
    SK_STORM
};
typedef struct {
    int code;
    const char *en, *en_n;  // (by day, at night)
    uint8_t ic_d, ic_n, sky;
} cond_t;
static const cond_t CONDS[] = {
        {0, "Sunny", "Clear", IC_SUN, IC_MOON, SK_CLEAR},
        {1, "Mostly clear", "Mostly clear", IC_FEW_D, IC_FEW_N, SK_FEW},
        {2, "Partly cloudy", "Partly cloudy", IC_PART_D, IC_PART_N, SK_PART},
        {3, "Cloudy", "Cloudy", IC_CLOUD, IC_CLOUD, SK_CLOUD},
        {45, "Fog", "Fog", IC_FOG, IC_FOG, SK_FOG},
        {48, "Freezing fog", "Freezing fog", IC_FOG, IC_FOG, SK_FOG},
        {51, "Light drizzle", "Light drizzle", IC_DRIZZLE, IC_DRIZZLE, SK_DRIZZLE},
        {53, "Drizzle", "Drizzle", IC_DRIZZLE, IC_DRIZZLE, SK_DRIZZLE},
        {55, "Heavy drizzle", "Heavy drizzle", IC_RAIN, IC_RAIN, SK_RAIN},
        {56, "Freezing drizzle", "Freezing drizzle", IC_SLEET, IC_SLEET, SK_DRIZZLE},
        {57, "Freezing drizzle", "Freezing drizzle", IC_SLEET, IC_SLEET, SK_DRIZZLE},
        {61, "Light rain", "Light rain", IC_DRIZZLE, IC_DRIZZLE, SK_DRIZZLE},
        {63, "Rain", "Rain", IC_RAIN, IC_RAIN, SK_RAIN},
        {65, "Heavy rain", "Heavy rain", IC_HEAVY, IC_HEAVY, SK_HEAVY},
        {66, "Freezing rain", "Freezing rain", IC_SLEET, IC_SLEET, SK_RAIN},
        {67, "Freezing rain", "Freezing rain", IC_SLEET, IC_SLEET, SK_HEAVY},
        {71, "Light snow", "Light snow", IC_SNOW, IC_SNOW, SK_SNOW},
        {73, "Snow", "Snow", IC_SNOW, IC_SNOW, SK_SNOW},
        {75, "Heavy snow", "Heavy snow", IC_SNOW, IC_SNOW, SK_SNOW},
        {77, "Snow grains", "Snow grains", IC_SNOW, IC_SNOW, SK_SNOW},
        {80, "Light showers", "Light showers", IC_SHOWER_D, IC_SHOWER_N, SK_DRIZZLE},
        {81, "Showers", "Showers", IC_SHOWER_D, IC_SHOWER_N, SK_RAIN},
        {82, "Heavy showers", "Heavy showers", IC_HEAVY, IC_HEAVY, SK_HEAVY},
        {85, "Snow showers", "Snow showers", IC_SNOW, IC_SNOW, SK_SNOW},
        {86, "Snow showers", "Snow showers", IC_SNOW, IC_SNOW, SK_SNOW},
        {95, "Thunderstorm", "Thunderstorm", IC_THUNDER, IC_THUNDER, SK_STORM},
        {96, "Storm and hail", "Storm and hail", IC_THUNDER, IC_THUNDER, SK_STORM},
        {99, "Storm and hail", "Storm and hail", IC_THUNDER, IC_THUNDER, SK_STORM},
};
static const cond_t *cond_of(int code)
{
    for (unsigned i = 0; i < sizeof CONDS / sizeof CONDS[0]; i++) {
        if (CONDS[i].code == code) {
            return &CONDS[i];
        }
    }
    // (an unknown code: the nearest lower code)
    const cond_t *best = &CONDS[0];
    for (unsigned i = 0; i < sizeof CONDS / sizeof CONDS[0]; i++) {
        if (CONDS[i].code <= code) {
            best = &CONDS[i];
        }
    }
    return best;
}

static const char T_FEELS[] = "FEELS LIKE";
static const char T_HUMID[] = "HUMIDITY";
static const char T_WIND[] = "WIND";
static const char T_GUSTS[] = "GUSTS";
static const char T_UV[] = "UV INDEX";
static const char T_SUN[] = "SUN";
static const char T_RISE[] = "SUNRISE";
static const char T_SET[] = "SUNSET";
static const char T_PRESS[] = "PRESSURE";
static const char T_VIS[] = "VISIBILITY";
static const char T_AIR[] = "AIR";
static const char T_MOON[] = "MOON";
static const char T_DEW[] = "DEW";
static const char T_HOURS[] = "NEXT HOURS";
static const char T_DAYS[] = "TEN DAYS";
static const char T_NEXTDAYS[] = "NEXT DAYS";
static const char T_RAIN[] = "RAIN";
static const char T_NOW[] = "NOW";
static const char T_TODAY[] = "TODAY";
static const char T_HIGH[] = "H";
static const char T_LOW[] = "L";
static const char T_UPD[] = "UPDATED";
static const char T_NOUPD[] = "COULD NOT UPDATE";
static const char T_RETRY[] = "TRY AGAIN";
static const char T_NOWIFI[] = "NO NETWORK";
static const char T_WIFI1[] = "CONNECT THE BOARD";  // (the two lines of the way to fix it)
static const char T_WIFI2[] = "IN SETUP > WIFI";
static const char T_FINDING[] = "FINDING YOUR PLACE";
static const char T_LOADING[] = "GETTING THE WEATHER";
static const char T_PULL[] = "PULL TO UPDATE";
static const char T_RELEASE[] = "RELEASE TO UPDATE";
// The credit of the data (the licence CC BY 4.0 of Open-Meteo): the words that it asks for. A narrow
// place shows it in two lines (T_CREDIT1, T_CREDIT2).
static const char T_CREDIT[] = "Weather data by Open-Meteo.com";
static const char T_CREDIT1[] = "Weather data by";
static const char T_CREDIT2[] = "Open-Meteo.com";
static const char T_PLACES[] = "PLACES";
static const char T_MYPLACE[] = "MY PLACE";
static const char T_ADD[] = "ADD A PLACE";
static const char T_SEARCH[] = "SEARCH";
static const char T_TYPE[] = "TYPE THE NAME OF A CITY";
static const char T_HOLD[] = "HOLD A PLACE TO REMOVE IT";
static const char T_NORES[] = "NO PLACE WITH THIS NAME";
static const char T_SEARCHING[] = "SEARCHING";
static const char T_FULL[] = "8 PLACES AT MOST";
static const char T_NORAIN[] = "NO RAIN IN THE NEXT HOURS";
static const char T_RAININ[] = "RAIN IN %d MIN";
static const char T_RAINAT[] = "RAIN AT %02d:%02d";
static const char T_RAINTO[] = "RAIN UNTIL %02d:%02d";
static const char T_RAINSTOP[] = "THE RAIN STOPS IN %d MIN";
static const char T_RAINLONG[] = "RAIN FOR THE NEXT HOURS";
static const char T_KM[] = "KM";

static const char *const DAYS[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
static const char *const UVL[5] = {"LOW", "MODERATE", "HIGH", "VERY HIGH", "EXTREME"};
static const char *const AQL[6] = {"GOOD", "MODERATE", "POOR", "UNHEALTHY", "VERY POOR", "HAZARDOUS"};
static const char *const MOONS[8] = {"NEW MOON",  "WAXING CRESCENT", "FIRST QUARTER", "WAXING GIBBOUS",
                                     "FULL MOON", "WANING GIBBOUS",  "LAST QUARTER",  "WANING CRESCENT"};
static const char *const DIRS[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};

static const char *const WUNIT_SHORT[4] = {"KM/H", "M/S", "MPH", "KN"};

// cities to add with no keyboard
typedef struct {
    const char *name;
    float lat, lon;
} preset_t;
static const preset_t PRESETS[] = {
        {"Rome", 41.9028f, 12.4964f},
        {"Milan", 45.4642f, 9.1900f},
        {"Naples", 40.8518f, 14.2681f},
        {"Turin", 45.0703f, 7.6869f},
        {"Florence", 43.7696f, 11.2558f},
        {"Bologna", 44.4949f, 11.3426f},
        {"Venice", 45.4408f, 12.3155f},
        {"Genoa", 44.4056f, 8.9463f},
        {"Palermo", 38.1157f, 13.3615f},
        {"Bari", 41.1171f, 16.8719f},
        {"Reggio Calabria", 38.1105f, 15.6613f},
        {"Catania", 37.5079f, 15.0830f},
        {"London", 51.5074f, -0.1278f},
        {"Paris", 48.8566f, 2.3522f},
        {"Berlin", 52.5200f, 13.4050f},
        {"Madrid", 40.4168f, -3.7038f},
        {"Barcelona", 41.3874f, 2.1686f},
        {"Lisbon", 38.7223f, -9.1393f},
        {"Amsterdam", 52.3676f, 4.9041f},
        {"Vienna", 48.2082f, 16.3738f},
        {"Zurich", 47.3769f, 8.5417f},
        {"Prague", 50.0755f, 14.4378f},
        {"Stockholm", 59.3293f, 18.0686f},
        {"Athens", 37.9838f, 23.7275f},
        {"Istanbul", 41.0082f, 28.9784f},
        {"Reykjavik", 64.1466f, -21.9426f},
        {"Cairo", 30.0444f, 31.2357f},
        {"Nairobi", -1.2921f, 36.8219f},
        {"Cape Town", -33.9249f, 18.4241f},
        {"Dubai", 25.2048f, 55.2708f},
        {"Mumbai", 19.0760f, 72.8777f},
        {"Delhi", 28.6139f, 77.2090f},
        {"Bangkok", 13.7563f, 100.5018f},
        {"Singapore", 1.3521f, 103.8198f},
        {"Hong Kong", 22.3193f, 114.1694f},
        {"Beijing", 39.9042f, 116.4074f},
        {"Seoul", 37.5665f, 126.9780f},
        {"Tokyo", 35.6762f, 139.6503f},
        {"Sydney", -33.8688f, 151.2093f},
        {"Auckland", -36.8485f, 174.7633f},
        {"New York", 40.7128f, -74.0060f},
        {"Chicago", 41.8781f, -87.6298f},
        {"Toronto", 43.6532f, -79.3832f},
        {"Los Angeles", 34.0522f, -118.2437f},
        {"Mexico City", 19.4326f, -99.1332f},
        {"Sao Paulo", -23.5505f, -46.6333f},
        {"Buenos Aires", -34.6037f, -58.3816f},
};
#define NPRESET ((int)(sizeof PRESETS / sizeof PRESETS[0]))
