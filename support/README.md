# Bug report delivery

The Windows and Steam Deck builds include the report form. It opens in the default browser in the game's language. The player can inspect and edit a copy of the current or previous log before submitting. The preview includes the session header and recent entries, up to about 48 KiB. Reopening the form replaces the local preview in the user's temporary directory under FF8-Reborn/report.html.

The relay sends to one maintainer address. The player's email, if provided, becomes the reply address. The email provider receives the form and selected log only when the player submits it.

## FormSubmit delivery

For an activated FormSubmit address, use the public form alias supplied in its activation email as the endpoint. The report form sends the selected log as a multipart file attachment. The player's browser displays the provider's confirmation or verification page. The recipient address is not needed in the distributed game files. The legacy JSON relay described below is still supported through the ReportURL override.

## Self-hosted relay

1. On the relay host, set REPORT_TO to the maintainer's mailbox, REPORT_FROM to an address on a verified Resend domain and RESEND_API_KEY to a sending key. Keep the key on the host.
2. Run the service with Node 22 or later using the command below. Put an HTTPS reverse proxy in front of its loopback port (8787 by default). Forward OPTIONS and POST on /reports, allow a 256 KiB body and rate-limit requests by client at the proxy. The service also limits valid submissions to 10 per peer and 60 total per hour per process. A proxy shares the per-peer quota.
3. Set default_endpoint in src/bug_report.h to the public HTTPS /reports URL before building both channels. For staging, set ReportURL under [Support] in FF8-Horizonte.ini instead. With no endpoint, the form offers a local JSON download.
4. Submit a synthetic report from a test build and check the destination mailbox for its attachment before publishing the installers or OTA updates.

    node support/report-server.mjs

Run the relay regression test without sending mail:

    node --test tests/report-server.test.mjs
