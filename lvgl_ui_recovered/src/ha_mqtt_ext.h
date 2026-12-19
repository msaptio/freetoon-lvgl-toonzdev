#ifndef TOON_HA_MQTT_EXT_H
#define TOON_HA_MQTT_EXT_H

/* Custom (msaptio fork): extra Home Assistant entities published on the
 * ha_mqtt.c connection, so the upstream file only carries a few hook calls.
 * Off unless the flag file /mnt/data/freetoon_ha_ext/enabled exists
 * (TOONUI_HA_EXT_FLAG overrides the path in the sim / tests). A flag file and
 * not a settings_t field: a new field would shift the plugin ABI offsets and
 * settings_save() drops keys it does not know. */

/* ha_mqtt.c hands its publish primitive over: ctx is its socket. */
typedef int (*ha_ext_pub_fn)(void * ctx, const char * topic, const char * payload, int retain);

int  ha_ext_enabled(void);
/* After the upstream discovery: the extra entity configs when enabled, an
 * empty retained config for each (HA removes them) when not. */
void ha_ext_discovery(ha_ext_pub_fn pub, void * ctx);
/* After each upstream state publish: freetoon/toon/energy when enabled. */
void ha_ext_state(ha_ext_pub_fn pub, void * ctx);

/* boxtalk.c handle_notify: the values hcb_rrd's loggers sample (indexes,
 * flows), keyed on the notifying device uuid. Cheap when off. */
void ha_ext_on_notify(const char * src_uuid, const char * xml);

#endif
