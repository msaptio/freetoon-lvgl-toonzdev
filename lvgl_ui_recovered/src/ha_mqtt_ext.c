/* ha_mqtt_ext.c - custom (msaptio fork): extra Home Assistant entities.
 *
 * Lot 1, energy: power, solar, gas and water now, the meter registers as
 * kWh / m3 indexes and today's totals, with the device / state classes the
 * HA Energy dashboard needs (total_increasing for the indexes).
 *
 * Published on the ha_mqtt.c connection (same broker, same "Toon" device,
 * same availability topic) to one retained JSON topic, freetoon/toon/energy.
 * A value that is not known is sent as null, which HA shows as "unknown":
 * never a false 0, which would break the Energy statistics.
 *
 * Off unless the flag file exists (see ha_mqtt_ext.h). Names are French,
 * whatever the screen language: this fork's HA is French. */
#include "ha_mqtt_ext.h"
#include "energy.h"
#include "energy_loggers.h"
#include "meteradapter.h"
#include "settings.h"
#include "http.h"
#include "zwave.h"
#include "rrd_push.h"
#include "boxtalk.h"
#include "thermostat.h"
#include "hist.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <time.h>
#include <pthread.h>

#define EXT_FLAG    "/mnt/data/freetoon_ha_ext/enabled"
#define T_EXT_AVAIL "freetoon/toon/availability"          /* = ha_mqtt.c T_AVAIL */
#define T_ENERGY    "freetoon/toon/energy"
/* = ha_mqtt.c HA_DEV: the same device, so HA groups everything under "Toon". */
#define EXT_DEV "\"dev\":{\"ids\":[\"freetoon_toon\"],\"name\":\"Toon\"," \
                "\"mf\":\"Quby / freetoon\",\"mdl\":\"Toon\"}"

int ha_ext_enabled(void) {
    const char * p = getenv("TOONUI_HA_EXT_FLAG");
    return access(p && *p ? p : EXT_FLAG, F_OK) == 0;
}

/* ---- descriptions and what is shown --------------------------------------
 * HA has no description field for MQTT entities: each entity gets a
 * "description" attribute (entity details > Attributes), read from one
 * retained JSON map on freetoon/toon/descriptions, keyed by unique id.
 * Plain UTF-8, no '"' or '\\' in the texts. */
#define T_DESC "freetoon/toon/descriptions"
static const char * const DESC[][2] = {
    { "freetoon_power",       "Consommation totale de la maison en ce moment, y compris le solaire autoconsommé." },
    { "freetoon_grid_power",  "Échange avec le réseau en ce moment : positif = achat, négatif = injection (consommation moins production solaire)." },
    { "freetoon_solar_power", "Production des panneaux solaires en ce moment." },
    { "freetoon_gas_flow",    "Débit de gaz en ce moment, mesuré par le capteur du compteur gaz." },
    { "freetoon_elec_high",   "Index du compteur électrique, tarif jour. Tableau Énergie : consommation du réseau." },
    { "freetoon_elec_low",    "Index du compteur électrique, tarif nuit. Tableau Énergie : consommation du réseau." },
    { "freetoon_prod_high",   "Électricité injectée sur le réseau, tarif jour. Tableau Énergie : retour au réseau." },
    { "freetoon_prod_low",    "Électricité injectée sur le réseau, tarif nuit. Tableau Énergie : retour au réseau." },
    { "freetoon_gas_total",   "Index du compteur gaz. Tableau Énergie : consommation de gaz." },
    { "freetoon_solar_total", "Production totale des panneaux solaires (compteur du kit solaire). Tableau Énergie : production solaire." },
    { "freetoon_elec_today",  "Électricité consommée par la maison depuis minuit, y compris le solaire autoconsommé." },
    { "freetoon_gas_today",   "Gaz consommé depuis minuit." },
    { "freetoon_water_total", "Index du compteur d'eau relié au Toon." },
    { "freetoon_water_flow",  "Débit d'eau en ce moment, mesuré par le compteur d'eau relié au Toon." },
    { "freetoon_program",     "Activé : le Toon suit le programme de la semaine. Désactivé : mode manuel, la consigne reste fixe." },
    { "freetoon_preheat",     "Le Toon démarre le chauffage plus tôt pour que la température soit atteinte à l'heure prévue par le programme." },
    { "freetoon_temp_offset", "Correction ajoutée à la température mesurée par le Toon, si son capteur lit trop haut ou trop bas (de -6 à +6 °C)." },
    { "freetoon_ch_type",     "Standard : limites par défaut de la chaudière. Manuel : limites réglées ci-dessous." },
    { "freetoon_ch_max_temp", "Température maximale de l'eau de chauffage demandée à la chaudière (OpenTherm)." },
    { "freetoon_ch_max_rate", "Vitesse de montée en température retenue par le Toon (°C par heure), utilisée notamment pour calculer le préchauffage." },
    { "freetoon_boiler_flow",   "Température de l'eau qui sort de la chaudière (OpenTherm)." },
    { "freetoon_boiler_return", "Température de l'eau qui revient à la chaudière (OpenTherm)." },
    { "freetoon_ch_pressure",   "Pression de l'eau du circuit de chauffage (OpenTherm)." },
    { "freetoon_ch_setpoint",   "Température d'eau demandée à la chaudière par le Toon (OpenTherm)." },
    { "freetoon_modulation",    "Puissance du brûleur en pourcentage (OpenTherm)." },
    { "freetoon_humidity",    "Humidité relative mesurée par le Toon." },
    { "freetoon_co2",         "CO2 estimé (eCO2) par le capteur de qualité d'air du Toon." },
    { "freetoon_tvoc",        "Composés organiques volatils mesurés par le capteur de qualité d'air du Toon." },
    { "freetoon_burner",      "Allumé quand le Toon demande du chauffage à la chaudière." },
    { "freetoon_dhw",         "Allumé quand la chaudière produit de l'eau chaude sanitaire (OpenTherm)." },
    { "freetoon_ot_error",    "Erreur signalée par la chaudière (OpenTherm)." },
    { "freetoon_cpu",         "Charge du processeur du Toon." },
    { "freetoon_mem",         "Mémoire vive libre sur le Toon. Une baisse continue sur plusieurs jours peut signaler un problème." },
    { "freetoon_soc_temp",    "Température interne du processeur du Toon." },
    { "freetoon_uptime",      "Temps écoulé depuis le dernier redémarrage du Toon." },
    { "freetoon_version",     "Version de FreeToon installée sur le Toon." },
};
#define DESC_N ((int)(sizeof(DESC) / sizeof(DESC[0])))

/* The discovery fragment that attaches the description, "" if none. */
static const char * dattr(const char * obj, char * buf, size_t n) {
    buf[0] = 0;
    for (int i = 0; i < DESC_N; i++)
        if (!strcmp(DESC[i][0], obj)) {
            snprintf(buf, n, "\"json_attr_t\":\"" T_DESC "\","
                     "\"json_attr_tpl\":\"{{ {'description': value_json.%s} | tojson }}\",", obj);
            break;
        }
    return buf;
}

static void desc_publish(ha_ext_pub_fn pub, void * ctx, int on) {
    if (!on) { pub(ctx, T_DESC, "", 1); return; }
    char b[6144];
    int n = snprintf(b, sizeof b, "{");
    for (int i = 0; i < DESC_N && n < (int)sizeof b; i++)
        n += snprintf(b + n, sizeof b - n, "%s\"%s\":\"%s\"", i ? "," : "", DESC[i][0], DESC[i][1]);
    if (n >= (int)sizeof b - 1) { fprintf(stderr, "[ha_ext] descriptions too long\n"); return; }
    b[n++] = '}'; b[n] = 0;
    pub(ctx, T_DESC, b, 1);
}

/* Entities that mean nothing on this Toon are removed from HA (empty
 * retained config): the OpenTherm-only ones when the boiler is driven
 * on/off (boiler_type 1, no boiler data at all), the water ones without a
 * water meter. Published again as soon as that changes. */
static const char * const OT_ONLY[] = {
    "freetoon_boiler_flow", "freetoon_boiler_return", "freetoon_ch_pressure",
    "freetoon_ch_setpoint", "freetoon_modulation", "freetoon_dhw", "freetoon_ot_error",
    "freetoon_ch_type", "freetoon_ch_max_temp",
};
static int vis_key(void) {
    return (toon_state.boiler_type == 1) * 2 + (water_configured() ? 1 : 0);
}
static int g_vis_key = -1;               /* key the last discovery used */
static int hidden(const char * obj) {
    if (toon_state.boiler_type == 1)
        for (unsigned i = 0; i < sizeof OT_ONLY / sizeof OT_ONLY[0]; i++)
            if (!strcmp(OT_ONLY[i], obj)) return 1;
    if (!water_configured() && !strncmp(obj, "freetoon_water_", 15)) return 1;
    return 0;
}

/* obj (unique id), name (JSON-escaped), JSON field, unit, device_class,
 * state_class, display precision */
typedef struct {
    const char * obj, * name, * field, * unit, * dev_cla, * stat_cla;
    int prec;
} ext_sensor_t;

static const ext_sensor_t S[] = {
    { "freetoon_power",       "Consommation \\u00e9lectrique", "power",       "W",
      "power",  "measurement",      0 },
    { "freetoon_grid_power",  "Puissance r\\u00e9seau",        "grid_power",  "W",
      "power",  "measurement",      0 },
    { "freetoon_solar_power", "Production solaire",            "solar_power", "W",
      "power",  "measurement",      0 },
    { "freetoon_gas_flow",    "D\\u00e9bit gaz",               "gas_flow",    "m\\u00b3/h",
      "volume_flow_rate", "measurement", 3 },
    { "freetoon_elec_high",   "Index \\u00e9lectricit\\u00e9 jour", "elec_high", "kWh",
      "energy", "total_increasing", 3 },
    { "freetoon_elec_low",    "Index \\u00e9lectricit\\u00e9 nuit", "elec_low",  "kWh",
      "energy", "total_increasing", 3 },
    { "freetoon_prod_high",   "Index production jour",         "prod_high",   "kWh",
      "energy", "total_increasing", 3 },
    { "freetoon_prod_low",    "Index production nuit",         "prod_low",    "kWh",
      "energy", "total_increasing", 3 },
    { "freetoon_gas_total",   "Index gaz",                     "gas_total",   "m\\u00b3",
      "gas",    "total_increasing", 3 },
    { "freetoon_solar_total", "Index production solaire",      "solar_total", "kWh",
      "energy", "total_increasing", 3 },
    { "freetoon_elec_today",  "\\u00c9lectricit\\u00e9 aujourd'hui", "elec_today", "kWh",
      "energy", "total_increasing", 2 },
    { "freetoon_gas_today",   "Gaz aujourd'hui",               "gas_today",   "m\\u00b3",
      "gas",    "total_increasing", 3 },
    { "freetoon_water_total", "Index eau",                     "water_total", "m\\u00b3",
      "water",  "total_increasing", 3 },
    { "freetoon_water_flow",  "D\\u00e9bit eau",               "water_flow",  "L/min",
      "volume_flow_rate", "measurement", 1 },
};
#define S_N ((int)(sizeof(S) / sizeof(S[0])))

/* ---- lot 2: heating settings ---------------------------------------------
 * The thermostat's installation settings, as the Verwarming window sets
 * them (thermostat.h: happ_thermstat, or ReToon / the master Toon, which
 * those functions handle). State on freetoon/toon/settings (retained JSON,
 * null = not read yet), commands on freetoon/toon/cmd/ext/<name>. Every
 * value is checked here against the window's own range, and every accepted
 * command is logged. */
#define T_SETTINGS  "freetoon/toon/settings"

typedef struct {
    const char * comp, * obj, * name, * field, * cmd, * extra;
} ext_ctl_t;
static const ext_ctl_t C[] = {
    { "switch", "freetoon_program", "Programme hebdomadaire", "program", "program",
      "\"pl_on\":\"ON\",\"pl_off\":\"OFF\",\"icon\":\"mdi:calendar-clock\"," },
    { "switch", "freetoon_preheat", "Pr\\u00e9chauffage intelligent", "preheat", "preheat",
      "\"pl_on\":\"ON\",\"pl_off\":\"OFF\",\"icon\":\"mdi:clock-fast\"," },
    { "number", "freetoon_temp_offset", "Correction de temp\\u00e9rature", "temp_offset", "temp_offset",
      "\"min\":-6,\"max\":6,\"step\":0.1,\"unit_of_meas\":\"\\u00b0C\",\"mode\":\"box\","
      "\"ent_cat\":\"config\",\"icon\":\"mdi:thermometer-plus\"," },
    { "select", "freetoon_ch_type", "R\\u00e9glage chauffage", "ch_type", "ch_type",
      "\"options\":[\"Standard\",\"Manuel\"],\"ent_cat\":\"config\",\"icon\":\"mdi:radiator\"," },
    { "number", "freetoon_ch_max_temp", "Temp\\u00e9rature max chauffage", "ch_max_temp", "ch_max_temp",
      "\"min\":6,\"max\":90,\"step\":1,\"unit_of_meas\":\"\\u00b0C\",\"mode\":\"box\","
      "\"dev_cla\":\"temperature\",\"ent_cat\":\"config\"," },
    { "number", "freetoon_ch_max_rate", "Vitesse de chauffe max", "ch_max_rate", "ch_max_rate",
      "\"min\":1,\"max\":8,\"step\":1,\"unit_of_meas\":\"\\u00b0C/h\",\"mode\":\"box\","
      "\"ent_cat\":\"config\",\"icon\":\"mdi:speedometer\"," },
};
#define C_N ((int)(sizeof(C) / sizeof(C[0])))

static void settings_discovery(ha_ext_pub_fn pub, void * ctx, int on) {
    char topic[96], b[1400], da[200];
    for (int i = 0; i < C_N; i++) {
        snprintf(topic, sizeof topic, "homeassistant/%s/%s/config", C[i].comp, C[i].obj);
        if (!on || hidden(C[i].obj)) { pub(ctx, topic, "", 1); continue; }
        snprintf(b, sizeof b,
            "{%s\"name\":\"%s\",\"uniq_id\":\"%s\",\"stat_t\":\"" T_SETTINGS "\","
            "\"val_tpl\":\"{{ value_json.%s }}\",\"cmd_t\":\"" HA_EXT_CMD "%s\",%s"
            "\"avty_t\":\"" T_EXT_AVAIL "\"," EXT_DEV "}",
            dattr(C[i].obj, da, sizeof da), C[i].name, C[i].obj, C[i].field, C[i].cmd, C[i].extra);
        pub(ctx, topic, b, 1);
    }
}

/* program_state: 1 BASE, 2 TEMPOVERRIDE (a change until the next block,
 * the program stays on), 8 LOCKEDBASE = on; 0 MANUAL = off; -1 unknown. */
static const char * program_onoff(void) {
    int ps = toon_state.program_state;
    return ps < 0 ? NULL : ps == 0 ? "OFF" : "ON";
}

static void settings_state(ha_ext_pub_fn pub, void * ctx) {
    const toon_state_t * t = &toon_state;
    const char * prog = program_onoff();
    int ch = t->ch_inst_valid;
    const char * ct = !ch ? NULL : t->ch_heating_type == CH_INST_STANDARD ? "Standard"
                    : t->ch_heating_type == CH_INST_MANUAL ? "Manuel" : NULL;
    char b[400], off[16], mt[16], mr[16];
    snprintf(off, sizeof off, t->temp_offset_valid ? "%.1f" : "null", (double)t->temp_offset);
    snprintf(mt, sizeof mt, ch ? "%.0f" : "null", (double)t->ch_max_temp);
    snprintf(mr, sizeof mr, ch ? "%.0f" : "null", (double)t->ch_max_rate);
    snprintf(b, sizeof b,
        "{\"program\":%s%s%s,\"preheat\":%s,\"temp_offset\":%s,"
        "\"ch_type\":%s%s%s,\"ch_max_temp\":%s,\"ch_max_rate\":%s}",
        prog ? "\"" : "", prog ? prog : "null", prog ? "\"" : "",
        t->program_state < 0 ? "null" : t->preheating_enabled ? "\"ON\"" : "\"OFF\"", off,
        ct ? "\"" : "", ct ? ct : "null", ct ? "\"" : "", mt, mr);
    pub(ctx, T_SETTINGS, b, 1);
}

/* A number from an MQTT payload: 1 when it is all number and finite. */
static int num_payload(const char * v, double * out) {
    char * e;
    double d = strtod(v, &e);
    while (*e == ' ' || *e == '\r' || *e == '\n') e++;
    if (e == v || *e || isnan(d) || isinf(d)) return 0;
    *out = d;
    return 1;
}

int ha_ext_cmd(const char * topic, const char * v) {
    size_t pl = sizeof(HA_EXT_CMD) - 1;
    if (strncmp(topic, HA_EXT_CMD, pl) != 0) return 0;
    const char * c = topic + pl;
    if (!ha_ext_enabled()) {
        fprintf(stderr, "[ha_ext] HA -> %s ignored (extension off)\n", c);
        return 1;
    }
    double d;
    int rc = -2;                               /* -2 = refused */
    if (!strcmp(c, "program")) {
        if (!strcmp(v, "ON"))       rc = thermostat_resume_schedule();
        else if (!strcmp(v, "OFF")) rc = thermostat_set_manual();
    } else if (!strcmp(c, "preheat")) {
        if (!strcmp(v, "ON"))       rc = thermostat_set_preheating(1);
        else if (!strcmp(v, "OFF")) rc = thermostat_set_preheating(0);
    } else if (!strcmp(c, "temp_offset")) {
        if (num_payload(v, &d) && d >= -6.0 && d <= 6.0)
            rc = thermostat_set_temp_offset((float)(floor(d * 10.0 + 0.5) / 10.0));
    } else if (!strcmp(c, "ch_type") || !strcmp(c, "ch_max_temp") || !strcmp(c, "ch_max_rate")) {
        /* the three go together, as in the window: a limit switches to Manuel */
        if (!toon_state.ch_inst_valid) {
            fprintf(stderr, "[ha_ext] HA -> %s=%s refused: heating settings not read yet\n", c, v);
            thermostat_get_ch_settings();
            return 1;
        }
        int type = toon_state.ch_heating_type == CH_INST_MANUAL ? CH_INST_MANUAL : CH_INST_STANDARD;
        int mt = (int)(toon_state.ch_max_temp + 0.5f), mr = (int)(toon_state.ch_max_rate + 0.5f);
        int ok = 1;
        if (!strcmp(c, "ch_type")) {
            if (!strcmp(v, "Standard"))   type = CH_INST_STANDARD;
            else if (!strcmp(v, "Manuel")) type = CH_INST_MANUAL;
            else ok = 0;
        } else if (num_payload(v, &d) && d == floor(d)) {
            type = CH_INST_MANUAL;
            if (!strcmp(c, "ch_max_temp")) { if (d >= 6 && d <= 90) mt = (int)d; else ok = 0; }
            else                           { if (d >= 1 && d <= 8)  mr = (int)d; else ok = 0; }
        } else ok = 0;
        if (ok) {
            rc = thermostat_set_ch_settings(type, mt, mr);
            if (rc == 0) thermostat_get_ch_settings();   /* read back */
        }
    }
    if (rc == -2) fprintf(stderr, "[ha_ext] HA -> %s=%s refused (out of range or unknown)\n", c, v);
    else          fprintf(stderr, "[ha_ext] HA -> %s=%s (%s)\n", c, v, rc == 0 ? "sent" : "send failed");
    return 1;
}

/* ---- lot 4: diagnostics, French names, no false 0 ------------------------
 * The Toon itself (CPU, free memory, SoC temperature, uptime, FreeToon
 * version) on freetoon/toon/diag; and the upstream ha_mqtt.c entities
 * published again under their own unique ids with French names, so HA
 * renames them without a new entity or history. Their state topic is the
 * upstream one; the boiler flow / return / pressure templates turn a 0
 * (nothing received from the boiler yet) into "unknown". When the
 * extension is off nothing is sent for them: ha_mqtt.c's own configs come
 * back at its next connect. Keep S_UP / B_UP in step with ha_mqtt.c's
 * S[] / B[] on a rebase. */
static int put(char * b, int n, int cap, const char * field, double v, int prec);

#ifndef BUILD_VERSION
#define BUILD_VERSION "dev"
#endif
#define T_DIAG      "freetoon/toon/diag"
#define T_UP_STATE  "freetoon/toon/state"                 /* = ha_mqtt.c T_STATE */

static const char * const S_UP[][6] = {    /* obj, FR name, field, unit, dev_class, no0 */
    { "freetoon_boiler_flow",   "Chaudi\\u00e8re d\\u00e9part",       "boiler_flow",   "\\u00b0C", "temperature", "1" },
    { "freetoon_boiler_return", "Chaudi\\u00e8re retour",             "boiler_return", "\\u00b0C", "temperature", "1" },
    { "freetoon_ch_pressure",   "Pression eau chauffage",             "pressure",      "bar",      "pressure",    "1" },
    { "freetoon_ch_setpoint",   "Consigne eau chauffage",             "ch_setpoint",   "\\u00b0C", "temperature", "" },
    { "freetoon_modulation",    "Modulation br\\u00fbleur",           "modulation",    "%",        "",            "" },
    { "freetoon_humidity",      "Humidit\\u00e9",                     "humidity",      "%",        "humidity",    "" },
    { "freetoon_co2",           "CO2",                                "co2",           "ppm",      "carbon_dioxide", "" },
    { "freetoon_tvoc",          "COV totaux",                         "tvoc",          "ppb",      "volatile_organic_compounds_parts", "" },
};
static const char * const B_UP[][4] = {    /* obj, FR name, field, dev_class */
    { "freetoon_burner",   "Br\\u00fbleur (chauffage)", "burner",   "heat" },
    { "freetoon_dhw",      "Eau chaude en cours",       "dhw",      "running" },
    { "freetoon_ot_error", "Erreur OpenTherm",          "ot_error", "problem" },
};
/* obj, name, field, unit, dev_class, state_class, precision (-1 = text) */
static const struct { const char * obj, * name, * field, * unit, * dc, * sc; int prec; } D[] = {
    { "freetoon_cpu",     "Processeur Toon",       "cpu",     "%",  "",            "measurement", 0 },
    { "freetoon_mem",     "M\\u00e9moire libre Toon", "mem_mb", "MB", "data_size",  "measurement", 0 },
    { "freetoon_soc_temp","Temp\\u00e9rature Toon", "soc_temp", "\\u00b0C", "temperature", "measurement", 1 },
    { "freetoon_uptime",  "Dur\\u00e9e de fonctionnement Toon", "uptime_h", "h", "duration", "measurement", 1 },
    { "freetoon_version", "Version FreeToon",      "version", "",   "",            "",            -1 },
};
#define D_N ((int)(sizeof(D) / sizeof(D[0])))

static void lot4_discovery(ha_ext_pub_fn pub, void * ctx, int on) {
    char topic[96], b[1400], tpl[200], dc[64], da[200];
    for (int i = 0; i < D_N; i++) {
        snprintf(topic, sizeof topic, "homeassistant/sensor/%s/config", D[i].obj);
        if (!on) { pub(ctx, topic, "", 1); continue; }
        char extra[200] = "";
        if (D[i].prec >= 0)
            snprintf(extra, sizeof extra, "\"unit_of_meas\":\"%s\",%s%s%s\"stat_cla\":\"%s\",\"sug_dsp_prc\":%d,",
                     D[i].unit, D[i].dc[0] ? "\"dev_cla\":\"" : "", D[i].dc, D[i].dc[0] ? "\"," : "",
                     D[i].sc, D[i].prec);
        snprintf(b, sizeof b,
            "{%s\"name\":\"%s\",\"uniq_id\":\"%s\",\"stat_t\":\"" T_DIAG "\","
            "\"val_tpl\":\"{{ value_json.%s }}\",%s\"ent_cat\":\"diagnostic\","
            "\"avty_t\":\"" T_EXT_AVAIL "\"," EXT_DEV "}",
            dattr(D[i].obj, da, sizeof da), D[i].name, D[i].obj, D[i].field, extra);
        pub(ctx, topic, b, 1);
    }
    if (!on) return;                      /* ha_mqtt.c's own configs return at its next connect */
    for (unsigned i = 0; i < sizeof S_UP / sizeof S_UP[0]; i++) {
        snprintf(topic, sizeof topic, "homeassistant/sensor/%s/config", S_UP[i][0]);
        if (hidden(S_UP[i][0])) { pub(ctx, topic, "", 1); continue; }
        if (S_UP[i][5][0])                /* 0 = nothing from the boiler yet -> unknown */
            snprintf(tpl, sizeof tpl, "{%% if value_json.%s|float(0) > 0 %%}{{ value_json.%s }}{%% else %%}None{%% endif %%}",
                     S_UP[i][2], S_UP[i][2]);
        else
            snprintf(tpl, sizeof tpl, "{{ value_json.%s }}", S_UP[i][2]);
        dc[0] = 0;
        if (S_UP[i][4][0]) snprintf(dc, sizeof dc, "\"dev_cla\":\"%s\",", S_UP[i][4]);
        snprintf(b, sizeof b,
            "{%s\"name\":\"%s\",\"uniq_id\":\"%s\",\"stat_t\":\"" T_UP_STATE "\","
            "\"val_tpl\":\"%s\",\"unit_of_meas\":\"%s\",%s"
            "\"stat_cla\":\"measurement\",\"avty_t\":\"" T_EXT_AVAIL "\"," EXT_DEV "}",
            dattr(S_UP[i][0], da, sizeof da), S_UP[i][1], S_UP[i][0], tpl, S_UP[i][3], dc);
        pub(ctx, topic, b, 1);
    }
    for (unsigned i = 0; i < sizeof B_UP / sizeof B_UP[0]; i++) {
        snprintf(topic, sizeof topic, "homeassistant/binary_sensor/%s/config", B_UP[i][0]);
        if (hidden(B_UP[i][0])) { pub(ctx, topic, "", 1); continue; }
        snprintf(b, sizeof b,
            "{%s\"name\":\"%s\",\"uniq_id\":\"%s\",\"stat_t\":\"" T_UP_STATE "\","
            "\"val_tpl\":\"{{ value_json.%s }}\",\"pl_on\":\"ON\",\"pl_off\":\"OFF\","
            "\"dev_cla\":\"%s\",\"avty_t\":\"" T_EXT_AVAIL "\"," EXT_DEV "}",
            dattr(B_UP[i][0], da, sizeof da), B_UP[i][1], B_UP[i][0], B_UP[i][2], B_UP[i][3]);
        pub(ctx, topic, b, 1);
    }
}

/* CPU use since the last call, from /proc/stat's first line; NAN the first time. */
static double cpu_pct(void) {
    static unsigned long long last_total, last_idle;
    FILE * f = fopen("/proc/stat", "r");
    if (!f) return NAN;
    unsigned long long u = 0, n = 0, sy = 0, id = 0, io = 0, irq = 0, sirq = 0, st = 0;
    int k = fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &u, &n, &sy, &id, &io, &irq, &sirq, &st);
    fclose(f);
    if (k < 4) return NAN;
    unsigned long long total = u + n + sy + id + io + irq + sirq + st, idle = id + io;
    double r = NAN;
    if (last_total && total > last_total)
        r = 100.0 * (double)((total - last_total) - (idle - last_idle)) / (double)(total - last_total);
    last_total = total; last_idle = idle;
    return r;
}
/* MemAvailable, else MemFree + Buffers + Cached (older kernels), in MB. */
static double mem_mb(void) {
    FILE * f = fopen("/proc/meminfo", "r");
    if (!f) return NAN;
    char line[128];
    long avail = -1, fr = -1, buf = 0, cach = 0, v;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "MemAvailable: %ld", &v) == 1) avail = v;
        else if (sscanf(line, "MemFree: %ld", &v) == 1) fr = v;
        else if (sscanf(line, "Buffers: %ld", &v) == 1) buf = v;
        else if (sscanf(line, "Cached: %ld", &v) == 1) cach = v;
    }
    fclose(f);
    long kb = avail >= 0 ? avail : fr >= 0 ? fr + buf + cach : -1;
    return kb < 0 ? NAN : kb / 1024.0;
}
static double read_first_double(const char * path) {
    FILE * f = fopen(path, "r");
    if (!f) return NAN;
    double d;
    int k = fscanf(f, "%lf", &d);
    fclose(f);
    return k == 1 ? d : NAN;
}

static void diag_state(ha_ext_pub_fn pub, void * ctx) {
    double t = read_first_double("/sys/class/thermal/thermal_zone0/temp");
    if (!isnan(t) && t > 1000) t /= 1000.0;              /* millidegrees */
    if (!isnan(t) && (t < -20 || t > 150)) t = NAN;
    double up = read_first_double("/proc/uptime");
    char b[300];
    int n = snprintf(b, sizeof b, "{");
    n = put(b, n, sizeof b, "cpu", cpu_pct(), 0);
    n = put(b, n, sizeof b, "mem_mb", mem_mb(), 0);
    n = put(b, n, sizeof b, "soc_temp", t, 1);
    n = put(b, n, sizeof b, "uptime_h", isnan(up) ? NAN : up / 3600.0, 1);
    if (n < (int)sizeof b - 40) n += snprintf(b + n, sizeof b - n, ",\"version\":\"%.24s\"}", BUILD_VERSION);
    else return;
    pub(ctx, T_DIAG, b, 1);
}

void ha_ext_discovery(ha_ext_pub_fn pub, void * ctx) {
    int on = ha_ext_enabled();
    char topic[96], b[1400], da[200];
    g_vis_key = vis_key();
    desc_publish(pub, ctx, on);
    for (int i = 0; i < S_N; i++) {
        snprintf(topic, sizeof topic, "homeassistant/sensor/%s/config", S[i].obj);
        if (!on || hidden(S[i].obj)) { pub(ctx, topic, "", 1); continue; }   /* removes it from HA */
        snprintf(b, sizeof b,
            "{%s\"name\":\"%s\",\"uniq_id\":\"%s\",\"stat_t\":\"" T_ENERGY "\","
            "\"val_tpl\":\"{{ value_json.%s }}\",\"unit_of_meas\":\"%s\","
            "\"dev_cla\":\"%s\",\"stat_cla\":\"%s\",\"sug_dsp_prc\":%d,"
            "\"avty_t\":\"" T_EXT_AVAIL "\"," EXT_DEV "}",
            dattr(S[i].obj, da, sizeof da), S[i].name, S[i].obj, S[i].field, S[i].unit,
            S[i].dev_cla, S[i].stat_cla, S[i].prec);
        pub(ctx, topic, b, 1);
    }
    fprintf(stderr, "[ha_ext] entities %s (boiler %s, water meter %s)\n",
            on ? "published" : "off (removed from HA)",
            toon_state.boiler_type == 1 ? "on/off: OpenTherm ones removed" : "OpenTherm",
            water_configured() ? "yes" : "no: water ones removed");
    settings_discovery(pub, ctx, on);
    lot4_discovery(pub, ctx, on);
}

/* One "field":value pair; NAN = not known -> null. */
static int put(char * b, int n, int cap, const char * field, double v, int prec) {
    if (n >= cap) return n;
    if (isnan(v)) return n + snprintf(b + n, cap - n, "%s\"%s\":null", n > 1 ? "," : "", field);
    return n + snprintf(b + n, cap - n, "%s\"%s\":%.*f", n > 1 ? "," : "", field, prec, v);
}
static double pos(double v)  { return v > 0 ? v : NAN; }   /* registers: > 0 or unknown */
static double nneg(double v) { return v >= 0 ? v : NAN; }  /* today / flows: >= 0 or unknown */

/* ---- what hcb_rrd samples ---------------------------------------------
 * The Toon's own history (hcb_rrd) samples, per logger, one device / state
 * variable named in config_hcb_rrd.xml. On a meter adapter those are
 * happ_pwrusage's output devices, which notify on every change: the
 * "_orig" quantity loggers carry the meter's own index (what the stock
 * "Meterstanden" shows), elec_flow the house's use, elec_solar_* the solar
 * meter. Seen on an analog meter + Engie solar kit (19/12/2026): the
 * powerUsage dataset (energy_readings) moves only now and then, the Z-Wave
 * endpoints count from another origin, GetCurrentUsage has no registers and
 * its powerProduction stays 0. So the notifies are the source; the hook is
 * one line in boxtalk.c handle_notify. */
enum { LG_NT, LG_LT, LG_NT_PRODU, LG_LT_PRODU, LG_GAS, LG_SOLAR_Q, LG_HOUSE_F, LG_SOLAR_F, LG_N };
static const char * const LG_NAME[LG_N][2] = {       /* preferred, fallback */
    { "elec_quantity_nt_orig", "elec_quantity_nt" },
    { "elec_quantity_lt_orig", "elec_quantity_lt" },
    { "elec_quantity_nt_produ", NULL },
    { "elec_quantity_lt_produ", NULL },
    { "gas_quantity", NULL },
    { "elec_solar_quantity", NULL },
    { "elec_flow", NULL },
    { "elec_solar_flow", NULL },
};
typedef struct { char dev[48], var[48]; double v; long at; } lg_t;
static lg_t g_lg[LG_N];
static long g_lg_map_at;
static pthread_mutex_t g_lg_mx = PTHREAD_MUTEX_INITIALIZER;

static void lg_refresh_map(void) {
    static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;   /* HA thread and BoxTalk thread */
    pthread_mutex_lock(&mx);
    long now = (long)time(NULL);
    if (g_lg_map_at && now - g_lg_map_at < 600) { pthread_mutex_unlock(&mx); return; }
    g_lg_map_at = now;
    char line[400];
    int o = 0;
    for (int i = 0; i < LG_N; i++) {
        char d[96] = "", sv[96] = "", v[96] = "";
        int rc = rrd_logger_source(LG_NAME[i][0], d, sizeof d, sv, sizeof sv, v, sizeof v);
        if ((rc != 0 || !d[0] || !strcmp(d, "placeholder")) && LG_NAME[i][1]) {
            d[0] = v[0] = 0;
            rc = rrd_logger_source(LG_NAME[i][1], d, sizeof d, sv, sizeof sv, v, sizeof v);
        }
        if (rc != 0 || !strcmp(d, "placeholder") || strlen(d) >= sizeof g_lg[0].dev ||
            !v[0] || strlen(v) >= sizeof g_lg[0].var)
            d[0] = v[0] = 0;
        pthread_mutex_lock(&g_lg_mx);
        if (strcmp(g_lg[i].dev, d)) { g_lg[i].v = 0; g_lg[i].at = 0; }   /* other device */
        snprintf(g_lg[i].dev, sizeof g_lg[i].dev, "%s", d);
        snprintf(g_lg[i].var, sizeof g_lg[i].var, "%s", v);
        pthread_mutex_unlock(&g_lg_mx);
        if (o < (int)sizeof line - 40)
            o += snprintf(line + o, sizeof line - (size_t)o, " %d=%.8s", i, d[0] ? d : "-");
    }
    fprintf(stderr, "[ha_ext] logger devices:%s\n", line);
    pthread_mutex_unlock(&mx);
}

/* An ElectricityFlowMeter notify from the solar flow device (elec_solar_flow
 * in config_hcb_rrd.xml, e.g. an analog solar kit) is the panels' output,
 * not the house: upstream boxtalk.c takes any flow as "power now", so the
 * dim screen showed the solar watts. 1 = skip it. The Toon's own adapter
 * only; works whether the HA extension is on or not. */
int ha_ext_skip_flow(const char * src_uuid) {
    if (!src_uuid || !src_uuid[0] || settings.client_mode ||
        ENERGY_SOURCE_OF(ENERGY_VAL_POWER) != ENERGY_SRC_ADAPTER) return 0;
    lg_refresh_map();
    int skip = 0;
    pthread_mutex_lock(&g_lg_mx);
    if (g_lg[LG_SOLAR_F].dev[0] && !strcmp(g_lg[LG_SOLAR_F].dev, src_uuid) &&
        strcmp(g_lg[LG_HOUSE_F].dev, src_uuid))
        skip = 1;
    pthread_mutex_unlock(&g_lg_mx);
    if (skip) {
        static int n;
        if (n < 3 && ++n) fprintf(stderr, "[ha_ext] solar flow notify not taken as house power (%.12s)\n", src_uuid);
    }
    return skip;
}

void ha_ext_on_notify(const char * src_uuid, const char * xml) {
    if (!src_uuid || !src_uuid[0] || !xml || !g_lg_map_at) return;
    long now = (long)time(NULL);
    pthread_mutex_lock(&g_lg_mx);
    for (int i = 0; i < LG_N; i++) {
        if (!g_lg[i].dev[0] || strcmp(g_lg[i].dev, src_uuid)) continue;
        char open[64];
        snprintf(open, sizeof open, "<%.48s>", g_lg[i].var);
        const char * p = strstr(xml, open);
        if (!p) continue;
        p += strlen(open);
        char * e;
        double v = strtod(p, &e);
        if (e != p && !isnan(v)) { g_lg[i].v = v; g_lg[i].at = now; }
    }
    pthread_mutex_unlock(&g_lg_mx);
}

/* The last notified value, NAN when none or older than max_age_s. */
static double lg_get(int i, long max_age_s) {
    pthread_mutex_lock(&g_lg_mx);
    double v = g_lg[i].at && (long)time(NULL) - g_lg[i].at <= max_age_s ? g_lg[i].v : NAN;
    pthread_mutex_unlock(&g_lg_mx);
    return v;
}

/* happ_pwrusage GetCurrentUsage (every publish): the house's use now
 * (powerUsage value, else avgValue), a fallback until the flow notifies
 * come. Some firmwares also give the registers (meterReading*, Wh / litres
 * of gas); Steven's does not. */
typedef struct { double use_w, prod_w, elec_hi, elec_lo, prod_hi, prod_lo, gas_l; } gcu_t;

/* The number after "key": inside [obj, end); NAN when absent or null. */
static double jnum_in(const char * obj, const char * end, const char * key) {
    char k[40];
    snprintf(k, sizeof k, "\"%s\"", key);
    size_t kl = strlen(k);
    for (const char * p = obj; p && p < end; p++) {
        p = strstr(p, k);
        if (!p || p >= end) break;
        const char * v = p + kl;
        while (*v == ' ' || *v == '\t') v++;
        if (*v != ':') continue;                  /* a longer key, or a value */
        v++;
        while (*v == ' ' || *v == '\t') v++;
        char * e;
        double d = strtod(v, &e);
        return e == v ? NAN : d;
    }
    return NAN;
}
/* [start, end) of the object after "name": */
static const char * jobj(const char * buf, const char * name, const char ** end) {
    char k[40];
    snprintf(k, sizeof k, "\"%s\"", name);
    const char * p = strstr(buf, k);
    if (!p) return NULL;
    p = strchr(p + strlen(k), '{');
    if (!p) return NULL;
    *end = strchr(p, '}');
    return *end ? p : NULL;
}
static double first(double a, double b) { return isnan(a) ? b : a; }

/* A register never goes down in what HA gets: a total_increasing sensor that
 * drops is taken as a meter reset, and the next value would then count the
 * whole index again (a huge spike in the Energy dashboard). A lower value
 * (the older dataset after a failed poll) is replaced by the last one sent. */
enum { RG_ELEC_HI, RG_ELEC_LO, RG_PROD_HI, RG_PROD_LO, RG_GAS, RG_SOLAR, RG_N };
static double g_last[RG_N];                     /* 0 = nothing sent yet */
static double mono(int i, double v) {
    if (isnan(v) || v <= 0) return g_last[i] > 0 ? g_last[i] : NAN;
    if (v < g_last[i]) return g_last[i];
    return g_last[i] = v;
}

static int read_gcu(gcu_t * g) {
    g->use_w = g->prod_w = g->elec_hi = g->elec_lo = g->prod_hi = g->prod_lo = g->gas_l = NAN;
    if (settings.client_mode || settings.energy_source != 0 || zwave_own_driver()) return 0;
    char buf[1536];
    if (http_fetch_to("http://127.0.0.1:10080/happ_pwrusage?action=GetCurrentUsage",
                      buf, sizeof buf, 2) != 0) return 0;
    const char * e, * o;
    if ((o = jobj(buf, "powerUsage", &e))) {
        g->use_w   = first(jnum_in(o, e, "value"), jnum_in(o, e, "avgValue"));
        g->elec_hi = jnum_in(o, e, "meterReading");
        g->elec_lo = jnum_in(o, e, "meterReadingLow");
    }
    if ((o = jobj(buf, "powerProduction", &e))) {
        g->prod_w  = first(jnum_in(o, e, "value"), jnum_in(o, e, "avgValue"));
        g->prod_hi = jnum_in(o, e, "meterReading");
        g->prod_lo = jnum_in(o, e, "meterReadingLow");
    }
    if ((o = jobj(buf, "gasUsage", &e))) g->gas_l = jnum_in(o, e, "meterReading");
    return 1;
}

/* The newest hourly history reading of a counter (raw unit), read at most
 * once a minute; NAN when there is none. */
enum { H_GAS, H_SOLAR, H_N };
static const char * const H_SERIES[H_N] = { "gas_quantity", "elec_solar_quantity" };
static double hist_now(int i) {
    static double v[H_N] = { NAN, NAN };
    static long at[H_N];
    long now = (long)time(NULL);
    if (now - at[i] >= 60) {
        double x = NAN;
        at[i] = now;
        /* not hist_last(): its one sample is the empty future bin of
         * elec_solar_quantity (futureBins=1); the newest reading of the
         * last two days instead */
        double d;
        if (hist_delta(H_SERIES[i], "5yrhours", now - 2 * 86400L, now, &d, &x,
                       HIST_LOCAL | HIST_QUICK) > 0 && x > 0) v[i] = x;
    }
    return v[i];
}
static double fmax_known(double a, double b) { return isnan(a) ? b : isnan(b) ? a : a > b ? a : b; }

void ha_ext_state(ha_ext_pub_fn pub, void * ctx) {
    if (!ha_ext_enabled()) return;
    if (vis_key() != g_vis_key) ha_ext_discovery(pub, ctx);   /* boiler type / water meter changed */
    int meter = settings.energy_source == 0 && !settings.client_mode;   /* the Toon's own adapter */
    int conn  = energy_connected();

    energy_readings_t r;
    energy_readings(&r);                       /* fills NAN for what is not known */
    if (meter) lg_refresh_map();
    gcu_t g;
    int live = read_gcu(&g);
    /* registers, first known of: the notified logger value (live), the
     * GetCurrentUsage register, the powerUsage dataset. A day old at most:
     * a quantity notifies only when it moves (gas in summer, solar at night). */
    #define REG(lg, gcu, ds) (!isnan(lg_get(lg, 86400)) ? lg_get(lg, 86400) : pos(gcu) > 0 ? (gcu) : (ds))
    double elec_hi = REG(LG_NT, g.elec_hi, r.elec_normal_wh);
    double elec_lo = REG(LG_LT, g.elec_lo, r.elec_low_wh);
    double prod_hi = REG(LG_NT_PRODU, g.prod_hi, r.prod_normal_wh);
    double prod_lo = REG(LG_LT_PRODU, g.prod_lo, r.prod_low_wh);
    /* gas and solar: their loggers notify rarely (the gas index stayed
     * frozen for days, solar is unknown after a restart until the panels
     * produce), and the dataset only refreshes at a restart. The newest
     * hourly history sample of the same logger (same unit) is taken too:
     * the higher of the two, mono() keeps it from going back. */
    double gas_l   = fmax_known(lg_get(LG_GAS, 86400), meter ? hist_now(H_GAS) : NAN);
    if (isnan(gas_l)) gas_l = pos(g.gas_l) > 0 ? g.gas_l : r.gas_l;
    if (isnan(gas_l) && energy_gas_m3() > 0) gas_l = energy_gas_m3() * 1000.0;
    double solar_q = fmax_known(lg_get(LG_SOLAR_Q, 86400), meter ? hist_now(H_SOLAR) : NAN);
    #undef REG
    elec_hi = mono(RG_ELEC_HI, elec_hi);
    elec_lo = mono(RG_ELEC_LO, elec_lo);
    prod_hi = mono(RG_PROD_HI, prod_hi);
    prod_lo = mono(RG_PROD_LO, prod_lo);
    gas_l   = mono(RG_GAS, gas_l);
    solar_q = mono(RG_SOLAR, solar_q);

    /* power: the house's use, the solar production and the grid draw
     * (house - solar, negative = export). Notified flows first (5 min). */
    double solar = lg_get(LG_SOLAR_F, 300);
    if (isnan(solar) && energy_have_solar()) solar = energy_solar_w();
    double house = lg_get(LG_HOUSE_F, 300), grid = NAN;
    if (isnan(house) && live && !isnan(g.use_w) && g.use_w >= 0) house = g.use_w;
    if (isnan(house) && conn && !meter) house = energy_power_w();
    if (!isnan(house)) grid = house - (isnan(solar) ? 0 : solar);

    char b[768];
    int n = snprintf(b, sizeof b, "{");
    n = put(b, n, sizeof b, "power",       house, 0);
    n = put(b, n, sizeof b, "grid_power",  grid, 0);
    n = put(b, n, sizeof b, "solar_power", solar, 0);
    n = put(b, n, sizeof b, "gas_flow",    meter && meter_state.gas_today_m3 >= 0   /* gasUsage seen */
                                           ? nneg(meter_state.gas_now_m3h) : NAN, 3);
    n = put(b, n, sizeof b, "elec_high",   elec_hi / 1000.0, 3);
    n = put(b, n, sizeof b, "elec_low",    elec_lo / 1000.0, 3);
    n = put(b, n, sizeof b, "prod_high",   prod_hi / 1000.0, 3);
    n = put(b, n, sizeof b, "prod_low",    prod_lo / 1000.0, 3);
    n = put(b, n, sizeof b, "gas_total",   gas_l / 1000.0, 3);
    n = put(b, n, sizeof b, "solar_total", solar_q / 1000.0, 3);
    n = put(b, n, sizeof b, "elec_today",  nneg(energy_elec_today_kwh()), 3);
    n = put(b, n, sizeof b, "gas_today",   nneg(energy_gas_today_m3()), 3);
    n = put(b, n, sizeof b, "water_total", water_available() ? pos(water_meter_m3()) : NAN, 3);
    n = put(b, n, sizeof b, "water_flow",  water_available() ? (double)water_now_lpm() : NAN, 1);
    if (n < (int)sizeof b - 1) { b[n++] = '}'; b[n] = 0; } else return;   /* never send a cut JSON */
    pub(ctx, T_ENERGY, b, 1);
    settings_state(pub, ctx);
    diag_state(pub, ctx);
}
