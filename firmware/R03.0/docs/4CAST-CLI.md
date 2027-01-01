# 4CAST terminal
The carousel no longer has a separate 4CAST card. The existing NEXUS
HTTP client and 4C2 parser now run from the ordinary terminal, USB CLI,
or existing command overlay. The request stays asynchronous when changing views.

1. Connect ADV to local Wi-Fi.
2. Run `4CAST HOST <private NEXUS IPv4>` (boot-local). The service must
   answer `GET /v1/4cast?zip=02129&units=F` on TCP port 8788.
3. Run `4CAST 02129 F` (or `4C 02129 F`).
4. Poll `4CAST STATUS`, then run `4CAST RESULT` for the validated forecast.
   `4CAST HOURLY`, `4CAST WEEK`, and `4CAST ALERTS` read the same cache.
5. `4CAST CANCEL` stops an in-flight request. Changing host/units while
   a request is active is refused.

The client reports pending, unavailable, malformed records, guard
cancellation, and timeout distinctly. No public HTTP routing, new
credential handling, webhook, or cloud service is added. Live service
availability must still be verified against the actual NEXUS host.
Existing `C5 4CAST <ZIP>` remains a separate explicit legacy route.
