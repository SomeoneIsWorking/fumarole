# The library comes back empty when Steam does not serve a request

Status: fixed 2026-12-24.

Reported 2026-12-24 from the Mac: `fumarole list` called several times in quick succession printed an empty list
instead of an error. The Mac's log lines were not kept, so which answer Steam gave there is not known; the code had
three that ended in `[]` and exit 0.

## Cause and fix

- `cm/client.cpp:Job::deliver` passed on `DestJobFailed`, the CM's word that it could not serve a job. It has no body,
  which parses as an answer with nothing in it: no packages, so no apps. It now fails the job, for every request.
- `account/product_info.cpp:ProductInfo` took any PICS answer as complete. An answer that leaves out a package or an app
  that was asked for, or names a package without its info, is now an error (`account/pics_answer.*`). A package or app
  Steam says it does not know stays absent, as does a package whose token it denies.
- `account/licences.cpp:Licences::resolve` took a licence list without licences as an account that owns nothing. Steam
  grants every account its package 0, so it is an error now.

An app whose text the web host answers 404 for still stays absent
([library-short-app-info-empty](library-short-app-info-empty.md)); any other answer there was an error already.

`tests/library_answer_test.cpp` gives each of these answers. On Fedora `list --json` still
names 407 games (448 active packages and 997 apps, all answered). The refusal itself has not been brought about on Steam.
