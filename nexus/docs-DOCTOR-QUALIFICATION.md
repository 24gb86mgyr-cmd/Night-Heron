# DOCTOR commissioning candidate

The default doctor remains read-only. --network permits an explicitly enrolled
SENTINEL VERSION probe. --mqtt-acl starts a brand-new disposable loopback
Mosquitto using a copy of the configured ACL file and generated throwaway
credentials. It tests MQTT 5 authenticated positive publication and delivery,
read-only user's negative PUBACK and non-forwarding. It never reads real broker
credentials or contacts the configured broker endpoint. Run as an unprivileged
account with mosquitto, mosquitto_passwd and pinned Paho installed. A PASS
qualifies the copied policy on that local broker, not a deployed broker.

C-01 validates core configuration, C-02 file permissions, C-03 actual clock
sync, C-04 both DBs and aggregate space, C-05 optional disposable ACL, C-06
optional read-only VERSION, C-07 loopback/peer/TLS policy and handoff port,
C-08 service UID, C-09 actual available memory/swap/thermal readings, C-10
weather contact presence and ZCTA header, C-11 firmware digest, C-12 backup
digest and SQLite quick_check. Set doctor.fourcast_config to the real gateway
configuration path locally. No automatic repair, firewall change, deployment,
restore, radio transmission or key provisioning. Hardware and production
commissioning checks remain separate.
