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
from itertools import zip_longest

from .chronicle import Chronicle, sanitize
from . import projection as privacy

T_SENTINEL_STATUS = "night-heron/sentinel/status"
T_OBSERVATIONS = "night-heron/sentinel/mesh/observations"
T_JOBS = "night-heron/sentinel/mesh/jobs"
T_NEXUS_STATUS = "night-heron/nexus/status"
T_V1_OBS = "night-heron/v1/observations"
T_V1_JOB = "night-heron/v1/jobs"


def _dumps(obj) -> bytes:
    return json.dumps(obj, separators=(",", ":"), sort_keys=True).encode()


class Publisher:
    """`client` is a paho-mqtt 2.x Client, or a test double with the same calls."""

    def __init__(self, chronicle: Chronicle, client, version: str, sources: list[str], clock=time.time,
                 ack_timeout: float = 5.0, versioned=False):
        self.chronicle, self.client, self.version, self.sources, self.clock = chronicle, client, version, sources, clock
        self.ack_timeout = ack_timeout
        self.versioned = versioned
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

    def _send(self, topic: str, payload: bytes, retain: bool = False, timeout: float | None = None) -> bool:
        info = self.client.publish(topic, payload, qos=1, retain=retain)
        try:
            info.wait_for_publish(self.ack_timeout if timeout is None else min(self.ack_timeout, timeout))
        except (RuntimeError, ValueError):
            return False
        return bool(info.is_published())

    def flush(self, limit: int = 50, budget_s: float | None = None) -> int:
        """Drain bounded batches; only acknowledged rows leave the outbox."""
        if not self.connected:
            return 0
        end = None if budget_s is None else time.monotonic() + budget_s
        sent = 0

        def send(topic, payload, retain=False):
            remaining = None if end is None else end - time.monotonic()
            if not self.connected or (remaining is not None and remaining <= 0):
                return False
            return self._send(topic, payload, retain=retain, timeout=remaining)

        # Stable shape even for zero or one enrolled source.
        nodes = {src: sanitize(self.chronicle.latest(src)) for src in self.sources}
        payload = _dumps({"schema": "NH-STATUS-AGGREGATE-1", "nodes": nodes})
        if self.last_status.get("aggregate") != payload:
            if not send(T_SENTINEL_STATUS, payload, retain=True):
                return sent
            self.last_status["aggregate"] = payload
            sent += 1
        observations = self.chronicle.unpublished_observations(limit)
        jobs = self.chronicle.unpublished_jobs(limit)
        rows = ([(o, None) for o in observations] + [(None, j) for j in jobs]
                if budget_s is None else zip_longest(observations, jobs))
        for obs, job in rows:
            if obs is not None:
                row_id = obs["id"]
                projected = privacy.observation(obs)
                if projected is None or not send(T_OBSERVATIONS, _dumps(projected)):
                    return sent
                if self.versioned:
                    v1=privacy.published_observation(obs)
                    if v1 is None or not send(T_V1_OBS,_dumps(v1)):return sent
                self.chronicle.mark_observation_published(row_id,(obs["source"],obs["boot_id"],obs["sequence"]))
                sent += 1
            if job is not None:
                projected = privacy.job(job)
                if projected is None or not send(T_JOBS, _dumps(projected)):
                    return sent
                if self.versioned:
                    v1=privacy.published_job(job)
                    if v1 is None or not send(T_V1_JOB,_dumps(v1)):return sent
                self.chronicle.mark_job_published(job["source"], job["token"], job["state"], job["code"],job["boot_id"],job["event_seq"])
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
