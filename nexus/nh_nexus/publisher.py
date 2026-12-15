"""MQTT publication of CHRONICLE contents (at-least-once, deduplicable).

Topics (NH-MESH-01 contract):
  night-heron/sentinel/status              retained, no secrets
  night-heron/sentinel/mesh/observations   QoS 1
  night-heron/sentinel/mesh/jobs           QoS 1
  night-heron/nexus/status                 retained + LWT

CHRONICLE is the outbox: a row is marked published only after the broker
acknowledges it, so a broker outage loses nothing. Every payload carries
(source, boot_id, sequence) or (source, token, state) so consumers can drop
QoS 1 redeliveries. Nothing is retained except the two status topics, and no
command topic is subscribed: NEXUS takes no instructions over MQTT.
"""
from __future__ import annotations

import json
import time

from .chronicle import Chronicle, sanitize

T_SENTINEL_STATUS = "night-heron/sentinel/status"
T_OBSERVATIONS = "night-heron/sentinel/mesh/observations"
T_JOBS = "night-heron/sentinel/mesh/jobs"
T_NEXUS_STATUS = "night-heron/nexus/status"


def _dumps(obj) -> bytes:
    return json.dumps(obj, separators=(",", ":"), sort_keys=True).encode()


class Publisher:
    """`client` is a paho-mqtt 2.x Client, or a test double with the same calls."""

    def __init__(self, chronicle: Chronicle, client, version: str, sources: list[str], clock=time.time,
                 ack_timeout: float = 5.0):
        self.chronicle, self.client, self.version, self.sources, self.clock = chronicle, client, version, sources, clock
        self.ack_timeout = ack_timeout
        self.connected = False
        self.last_status: dict[str, bytes] = {}
        client.will_set(T_NEXUS_STATUS, _dumps({"state": "offline", "version": version}), qos=1, retain=True)

    # paho callbacks (VERSION2 signatures)
    def on_connect(self, client, userdata, flags, reason_code, properties=None):
        # paho 2.x passes a ReasonCode (with .is_failure); older shapes pass an int
        failed = reason_code.is_failure if hasattr(reason_code, "is_failure") else reason_code != 0
        self.connected = not failed
        if self.connected:
            self.last_status.clear()  # republish retained status after a reconnect
            client.publish(T_NEXUS_STATUS, _dumps({"state": "online", "version": self.version, "since": self.clock()}),
                           qos=1, retain=True)

    def on_disconnect(self, client, userdata, flags, reason_code, properties=None):
        self.connected = False

    def _send(self, topic: str, payload: bytes, retain: bool = False) -> bool:
        info = self.client.publish(topic, payload, qos=1, retain=retain)
        try:
            info.wait_for_publish(self.ack_timeout)
        except (RuntimeError, ValueError):
            return False
        return bool(info.is_published())

    def flush(self, limit: int = 50) -> int:
        if not self.connected:
            return 0
        sent = 0
        # Preserve the single-source legacy shape. For multiple configured
        # sources publish one aggregate, never last-writer-wins retained state.
        nodes = {src: sanitize(self.chronicle.latest(src)) for src in self.sources}
        if len(nodes) == 1:
            src, latest = next(iter(nodes.items()))
            state = {"source": src, **latest} if latest else None
        else:
            state = {"schema": "NH-STATUS-AGGREGATE-1", "nodes": nodes} if nodes else None
        if state is not None:
            payload = _dumps(state)
            if self.last_status.get("aggregate") != payload and self._send(T_SENTINEL_STATUS, payload, retain=True):
                self.last_status["aggregate"] = payload
                sent += 1
        for obs in self.chronicle.unpublished_observations(limit):
            row_id = obs.pop("id")
            if not self._send(T_OBSERVATIONS, _dumps(obs)):
                return sent
            self.chronicle.mark_observation_published(row_id)
            sent += 1
        for job in self.chronicle.unpublished_jobs(limit):
            if not self._send(T_JOBS, _dumps(job)):
                return sent
            self.chronicle.mark_job_published(job["source"], job["token"], job["state"], job["code"])
            sent += 1
        return sent


def make_paho_client(cfg: dict, client_id: str):
    """Builds a paho-mqtt 2.x client from the [mqtt] config table."""
    import paho.mqtt.client as mqtt  # pinned in requirements.lock

    c = mqtt.Client(callback_api_version=mqtt.CallbackAPIVersion.VERSION2, client_id=client_id, clean_session=True)
    if cfg.get("username"):
        password = None
        if cfg.get("password_file"):
            with open(cfg["password_file"], encoding="utf-8") as f:
                password = f.read().strip()
        c.username_pw_set(cfg["username"], password)
    if cfg.get("tls"):
        c.tls_set(ca_certs=cfg.get("ca_file"))
    c.reconnect_delay_set(min_delay=1, max_delay=120)  # bounded backoff
    return c
