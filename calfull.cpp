/* ================================================================= */
/*  CALFULL  -  full screen CALENDAR /400 for IBM i V6R1             */
/*                                                                   */
/*  Real 5250 UI through display file CALDSP (see caldsp.dds):      */
/*    - month grid, day view with an Opt column, add screen,        */
/*      half year view                                              */
/*    - function keys, underlined entry fields, cursor positioning  */
/*    - CHECK(LC) on entry fields so lowercase survives             */
/*                                                                   */
/*  Record I/O via <recio.h>. The structs below MUST match the      */
/*  display file buffers. Expected sizes (verify with               */
/*  DSPFFD JOHNLIB/CALDSP if anything looks shifted):               */
/*      MAIN    output 986   input  12                              */
/*      DAYVW   output 1030  input  20                              */
/*      ADDEV   output 308   input  78                              */
/*      YEARVW  output 1253  input  1                               */
/*                                                                   */
/*  Data file: CALFILE env var, else DEFAULTFILE below.             */
/* ================================================================= */

#include <recio.h>
#include <unistd.h>
#include <pwd.h>
#include <sys/stat.h>
#include <cerrno>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cctype>

using namespace std;

static const char *DSPFNAME = "*LIBL/CALDSP";

static const int MAXEVENTS = 1000;
static const int TEXTLEN   = 61;

/* ----------------------------------------------------------------- */
/*  SCREEN BUFFERS - char only, so no padding, layout = DDS order    */
/* ----------------------------------------------------------------- */

struct MainOut {
  char csrrec[10];
  char csrfld[10];
  char csrpos[4];
  char hdr1[78];
  char mtitle[40];
  char cat1[14];
  char dayhdr[42];
  char cat2[14];
  char grid1[42];
  char cat3[14];
  char grid2[42];
  char cat4[14];
  char grid3[42];
  char cat5[14];
  char grid4[42];
  char cat6[14];
  char grid5[42];
  char grid6[42];
  char evh[40];
  char evt[5][74];
  char msgl[74];
  char seldt[12];
  char fkey1[78];
};
struct MainIn {
  char csrrec[10];
  char csrfld[10];
  char csrpos[4];
  char seldt[12];
};

struct DayOut {
  char dhdr[78];
  char dtitle[60];
  char dinfo[60];
  char colhdr[40];
  char dl[10][64];
  char dmsg[74];
  char dfkey[78];
};
struct DayIn {
  char opt[10][2];
};

struct AddOut {
  char ahdr[78];
  char adate[12];
  char atime[5];
  char afreq[1];
  char auntil[12];
  char ashare[1];
  char adesc[60];
  char amsg[74];
  char afkey[78];
};
struct AddIn {
  char adate[12];
  char atime[5];
  char afreq[1];
  char auntil[12];
  char ashare[1];
  char adesc[60];
};

struct WeekOut {
  char whid[1];
  char whdr[78];
  char wtitle[60];
  char wl[14][74];
  char wfkey[78];
};
struct WeekIn {
  char whid[1];
};

struct SrchOut {
  char shdr[78];
  char sneedle[30];
  char scolh[60];
  char sl[12][74];
  char smsg[74];
  char sfkey[78];
};
struct SrchIn {
  char sneedle[30];
};

struct SendOut {
  char nhdr[78];
  char ninfo[74];
  char nuser[10];
  char nnote[50];
  char nmsg[74];
  char nfkey[78];
};
struct SendIn {
  char nuser[10];
  char nnote[50];
};

struct PrtOut {
  char phdr[78];
  char pfrom[12];
  char pto[12];
  char pgrid[1];
  char poff[1];
  char pper[1];
  char pcat[1];
  char pmsg[74];
  char pfkey[78];
};
struct PrtIn {
  char pfrom[12];
  char pto[12];
  char pgrid[1];
  char poff[1];
  char pper[1];
  char pcat[1];
};

struct YearOut {
  char yhid[1];
  char yhdr[78];
  char ytitle[40];
  char yl[16][66];
  char yfkey[78];
};
struct YearIn {
  char yhid[1];
};

/* compile time size checks - a negative array size stops the build */
typedef char chkMainO[(sizeof(MainOut) == 1094) ? 1 : -1];
typedef char chkMainI[(sizeof(MainIn)  ==   36) ? 1 : -1];
typedef char chkSndO [(sizeof(SendOut) ==  364) ? 1 : -1];
typedef char chkSndI [(sizeof(SendIn)  ==   60) ? 1 : -1];
typedef char chkPrtO [(sizeof(PrtOut)  ==  258) ? 1 : -1];
typedef char chkPrtI [(sizeof(PrtIn)   ==   28) ? 1 : -1];
typedef char chkDayO [(sizeof(DayOut)  == 1030) ? 1 : -1];
typedef char chkDayI [(sizeof(DayIn)   ==   20) ? 1 : -1];
typedef char chkAddO [(sizeof(AddOut)  ==  321) ? 1 : -1];
typedef char chkAddI [(sizeof(AddIn)   ==   91) ? 1 : -1];
typedef char chkWkO  [(sizeof(WeekOut) == 1253) ? 1 : -1];
typedef char chkWkI  [(sizeof(WeekIn)  ==    1) ? 1 : -1];
typedef char chkSrO  [(sizeof(SrchOut) == 1208) ? 1 : -1];
typedef char chkSrI  [(sizeof(SrchIn)  ==   30) ? 1 : -1];
typedef char chkYrO  [(sizeof(YearOut) == 1253) ? 1 : -1];
typedef char chkYrI  [(sizeof(YearIn)  ==    1) ? 1 : -1];

/* ----------------------------------------------------------------- */
/*  NAMES                                                             */
/* ----------------------------------------------------------------- */

static const char *MONTHNAME[13] = {
  "", "January", "February", "March", "April", "May", "June",
  "July", "August", "September", "October", "November", "December"
};

static const char *DAYNAME[7] = {
  "Sunday", "Monday", "Tuesday", "Wednesday",
  "Thursday", "Friday", "Saturday"
};

/* ----------------------------------------------------------------- */
/*  DATE CORE                                                         */
/* ----------------------------------------------------------------- */

static bool isLeap(int y)
{
  return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0);
}

static int daysInMonth(int y, int m)
{
  static const int dm[13] = { 0, 31, 28, 31, 30, 31, 30,
                              31, 31, 30, 31, 30, 31 };
  if (m == 2 && isLeap(y)) {
    return 29;
  }
  if (m < 1 || m > 12) {
    return 0;
  }
  return dm[m];
}

static long daysFromCivil(int y, int m, int d)
{
  long yy = (long)y;
  long era, yoe, doy, doe;

  yy -= (m <= 2) ? 1 : 0;
  era = (yy >= 0 ? yy : yy - 399) / 400;
  yoe = yy - era * 400;
  doy = (153L * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097L + doe - 719468L;
}

static void civilFromDays(long z, int *y, int *m, int *d)
{
  long era, doe, yoe, yy, doy, mp;

  z += 719468L;
  era = (z >= 0 ? z : z - 146096L) / 146097L;
  doe = z - era * 146097L;
  yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  yy  = yoe + era * 400;
  doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  mp  = (5 * doy + 2) / 153;
  *d = (int)(doy - (153 * mp + 2) / 5 + 1);
  *m = (int)(mp + (mp < 10 ? 3 : -9));
  *y = (int)(yy + (*m <= 2 ? 1 : 0));
}

static int dayOfWeek(int y, int m, int d)
{
  long z = daysFromCivil(y, m, d) + 4;
  long r = z % 7;

  if (r < 0) {
    r += 7;
  }
  return (int)r;
}

static int dayOfYear(int y, int m, int d)
{
  return (int)(daysFromCivil(y, m, d) - daysFromCivil(y, 1, 1)) + 1;
}

static int isoWeek(int y, int m, int d, int *isoYear)
{
  long days = daysFromCivil(y, m, d);
  int  wd   = dayOfWeek(y, m, d);
  int  iso  = (wd == 0) ? 7 : wd;
  long thu  = days - iso + 4;
  int  ty, tm, td;

  civilFromDays(thu, &ty, &tm, &td);
  if (isoYear != 0) {
    *isoYear = ty;
  }
  return (int)((thu - daysFromCivil(ty, 1, 1)) / 7) + 1;
}

static bool validDate(int y, int m, int d)
{
  if (y < 1 || y > 9999) {
    return false;
  }
  if (m < 1 || m > 12) {
    return false;
  }
  if (d < 1 || d > daysInMonth(y, m)) {
    return false;
  }
  return true;
}

static void todayIs(int *y, int *m, int *d)
{
  time_t     t  = time(0);
  struct tm *lt = localtime(&t);

  if (lt == 0) {
    *y = 1970; *m = 1; *d = 1;
    return;
  }
  *y = lt->tm_year + 1900;
  *m = lt->tm_mon + 1;
  *d = lt->tm_mday;
}

/* ----------------------------------------------------------------- */
/*  EVENT STORE (same file format as the line mode version)           */
/* ----------------------------------------------------------------- */

struct Event {
  int  y, m, d;           /* start date                             */
  int  hhmm;              /* -1 = all day                           */
  char freq;              /* O D K W M Y                            */
  int  uy, um, ud;        /* repeat-until date, uy = 0 means never  */
  int  shared;            /* 1 = office wide (lives in shared file) */
  char text[TEXTLEN];
};

static Event  g_ev[MAXEVENTS];
static int    g_nev = 0;
static string g_path;           /* personal file */
static string g_shpath;         /* office file   */

static char normFreq(char c)
{
  c = (char)toupper((unsigned char)c);
  if (c == 'D' || c == 'K' || c == 'W' || c == 'M' || c == 'Y') {
    return c;
  }
  return 'O';
}

static const char *freqWord(char f)
{
  switch (f) {
    case 'D': return "Daily";
    case 'K': return "Workdays";
    case 'W': return "Weekly";
    case 'M': return "Monthly";
    case 'Y': return "Yearly";
    default:  return "Once";
  }
}

static bool eventOn(const Event &e, int y, int m, int d)
{
  long ds = daysFromCivil(y, m, d);
  long st = daysFromCivil(e.y, e.m, e.d);
  int  dim;

  if (ds < st) {
    return false;
  }
  if (e.uy > 0 && ds > daysFromCivil(e.uy, e.um, e.ud)) {
    return false;
  }
  switch (e.freq) {
    case 'D':
      return true;
    case 'K': {
      int wd = dayOfWeek(y, m, d);
      return (wd >= 1 && wd <= 5);
    }
    case 'W':
      return dayOfWeek(y, m, d) == dayOfWeek(e.y, e.m, e.d);
    case 'M':
      dim = daysInMonth(y, m);
      return (d == e.d) || (e.d > dim && d == dim);
    case 'Y':
      if (m != e.m) {
        return false;
      }
      dim = daysInMonth(y, m);
      return (d == e.d) || (e.d > dim && d == dim);
    default:
      return ds == st;
  }
}

static bool dayHasEvent(int y, int m, int d)
{
  int i;

  for (i = 0; i < g_nev; i++) {
    if (eventOn(g_ev[i], y, m, d)) {
      return true;
    }
  }
  return false;
}

/* One file, one shared flag. Reads both the old 4-field format     */
/* (YYYYMMDD|HHMM|rep|text) and the new 5-field one                 */
/* (YYYYMMDD|HHMM|F|UNTIL|text). Old rep: 0 = once, 1 = yearly.     */
static void loadFile(const char *path, int sharedFlag)
{
  FILE *fp;
  char  line[300];

  fp = fopen(path, "r");
  if (fp == 0) {
    return;
  }
  while (g_nev < MAXEVENTS && fgets(line, (int)sizeof(line), fp)) {
    char  *b1, *b2, *b3, *b4;
    char  *txt;
    long   ymd, until = 0;
    int    hhmm;
    char   f;
    size_t n;

    b1 = strchr(line, '|');
    if (b1 == 0) { continue; }
    b2 = strchr(b1 + 1, '|');
    if (b2 == 0) { continue; }
    b3 = strchr(b2 + 1, '|');
    if (b3 == 0) { continue; }

    ymd  = atol(line);
    hhmm = atoi(b1 + 1);

    if (isalpha((unsigned char)b3[-1]) ||
        isalpha((unsigned char)b2[1])) {
      /* new format: freq letter between b2 and b3 */
      f  = normFreq(b2[1]);
      b4 = strchr(b3 + 1, '|');
      if (b4 == 0) { continue; }
      until = atol(b3 + 1);
      txt   = b4 + 1;
    } else {
      /* old format: numeric rep between b2 and b3 */
      f   = (atoi(b2 + 1) == 1) ? 'Y' : 'O';
      txt = b3 + 1;
    }

    n = strlen(txt);
    while (n > 0 && (txt[n - 1] == '\n' || txt[n - 1] == '\r')) {
      txt[--n] = '\0';
    }

    g_ev[g_nev].y      = (int)(ymd / 10000L);
    g_ev[g_nev].m      = (int)((ymd / 100L) % 100L);
    g_ev[g_nev].d      = (int)(ymd % 100L);
    g_ev[g_nev].hhmm   = hhmm;
    g_ev[g_nev].freq   = f;
    g_ev[g_nev].uy     = (int)(until / 10000L);
    g_ev[g_nev].um     = (int)((until / 100L) % 100L);
    g_ev[g_nev].ud     = (int)(until % 100L);
    g_ev[g_nev].shared = sharedFlag;
    strncpy(g_ev[g_nev].text, txt, TEXTLEN - 1);
    g_ev[g_nev].text[TEXTLEN - 1] = '\0';
    g_nev++;
  }
  fclose(fp);
}

static void loadEvents()
{
  g_nev = 0;
  loadFile(g_path.c_str(), 0);
  loadFile(g_shpath.c_str(), 1);
}

static bool saveFile(const char *path, int sharedFlag, int isShared)
{
  FILE *fp;
  int   i, count = 0;

  for (i = 0; i < g_nev; i++) {
    if (g_ev[i].shared == sharedFlag) {
      count++;
    }
  }
  fp = fopen(path, "w");
  if (fp == 0) {
    return (count == 0);   /* nothing to write anyway - not fatal */
  }
  for (i = 0; i < g_nev; i++) {
    long ymd, until;

    if (g_ev[i].shared != sharedFlag) {
      continue;
    }
    ymd = (long)g_ev[i].y * 10000L + (long)g_ev[i].m * 100L
        + (long)g_ev[i].d;
    until = (long)g_ev[i].uy * 10000L + (long)g_ev[i].um * 100L
          + (long)g_ev[i].ud;
    fprintf(fp, "%ld|%d|%c|%ld|%s\n", ymd, g_ev[i].hhmm,
            g_ev[i].freq, until, g_ev[i].text);
  }
  fclose(fp);
  if (isShared) {
    chmod(path, 0666);   /* everyone in the office can update it  */
  }
  return true;
}

/* Returns: 0 all good, 1 personal failed, 2 shared failed          */
static int saveEvents()
{
  int rc = 0;

  if (!saveFile(g_path.c_str(), 0, 0)) {
    rc |= 1;
  }
  if (!saveFile(g_shpath.c_str(), 1, 1)) {
    rc |= 2;
  }
  return rc;
}

/* Indexes of events on a date, sorted by time. Returns how many.    */
static int eventsFor(int y, int m, int d, int *idx, int maxidx)
{
  bool used[MAXEVENTS];
  int  i, slot, best, got = 0;

  for (i = 0; i < g_nev; i++) {
    used[i] = false;
  }
  for (slot = 0; slot < maxidx; slot++) {
    best = -1;
    for (i = 0; i < g_nev; i++) {
      if (used[i] || !eventOn(g_ev[i], y, m, d)) {
        continue;
      }
      if (best < 0 || g_ev[i].hhmm < g_ev[best].hhmm) {
        best = i;
      }
    }
    if (best < 0) {
      break;
    }
    used[best] = true;
    idx[got++] = best;
  }
  return got;
}

/* ----------------------------------------------------------------- */
/*  FIELD HELPERS                                                     */
/* ----------------------------------------------------------------- */

static void put(char *dst, int len, const string &s)
{
  int i;

  for (i = 0; i < len; i++) {
    dst[i] = (i < (int)s.length()) ? s[i] : ' ';
  }
}

static string get(const char *src, int len)
{
  int    end = len;
  int    beg = 0;
  string s;
  int    i;

  while (end > 0 && (src[end - 1] == ' ' || src[end - 1] == '\0')) {
    end--;
  }
  while (beg < end && src[beg] == ' ') {
    beg++;
  }
  for (i = beg; i < end; i++) {
    s += src[i];
  }
  return s;
}

static string upperOf(const string &s)
{
  string out;
  size_t i;

  for (i = 0; i < s.length(); i++) {
    out += (char)toupper((unsigned char)s[i]);
  }
  return out;
}

static int grabNumbers(const string &s, long *out, int maxn)
{
  int    got = 0;
  size_t i   = 0;

  while (i < s.length() && got < maxn) {
    if (isdigit((unsigned char)s[i])) {
      string num;
      while (i < s.length() && isdigit((unsigned char)s[i])) {
        num += s[i];
        i++;
      }
      out[got++] = atol(num.c_str());
    } else {
      i++;
    }
  }
  return got;
}

static bool parseDate(const string &s, int *y, int *m, int *d)
{
  long n[4];
  int  got;

  if (s.empty() || upperOf(s) == "TODAY") {
    todayIs(y, m, d);
    return true;
  }
  got = grabNumbers(s, n, 4);
  if (got == 1 && n[0] >= 10000000L) {
    *y = (int)(n[0] / 10000L);
    *m = (int)((n[0] / 100L) % 100L);
    *d = (int)(n[0] % 100L);
  } else if (got >= 3) {
    if (n[0] > 31) {
      *y = (int)n[0]; *m = (int)n[1]; *d = (int)n[2];
    } else {
      *m = (int)n[0]; *d = (int)n[1]; *y = (int)n[2];
    }
  } else {
    return false;
  }
  return validDate(*y, *m, *d);
}

static bool parseTime(const string &s, int *hhmm)
{
  long n[4];
  int  got, hh, mm;

  if (s.empty()) {
    *hhmm = -1;
    return true;
  }
  got = grabNumbers(s, n, 4);
  if (got == 1) {
    if (n[0] < 100) { hh = (int)n[0]; mm = 0; }
    else            { hh = (int)(n[0] / 100); mm = (int)(n[0] % 100); }
  } else if (got >= 2) {
    hh = (int)n[0];
    mm = (int)n[1];
  } else {
    return false;
  }
  if (hh < 0 || hh > 23 || mm < 0 || mm > 59) {
    return false;
  }
  *hhmm = hh * 100 + mm;
  return true;
}

static string timeText(int hhmm)
{
  char buf[16];

  if (hhmm < 0) {
    return "all day";
  }
  sprintf(buf, "%02d:%02d  ", hhmm / 100, hhmm % 100);
  return string(buf);
}

static string dateText(int y, int m, int d)
{
  char buf[16];

  sprintf(buf, "%d/%d/%d", m, d, y);
  return string(buf);
}

/* ----------------------------------------------------------------- */
/*  DISPLAY FILE PLUMBING                                             */
/* ----------------------------------------------------------------- */

static _RFILE *g_dsp = 0;
static char    g_ind[99];

/* IDLE CAT: set to 0 to disable the timed-read animation and fall  */
/* back to plain reads if the box does not like INVITE/WAITRCD.     */
#define IDLE_CAT 1

/* Per user data file: <home>/calendar.dat for whoever is signed   */
/* on. If their home directory does not exist, fall back to a per  */
/* user file in /tmp so the program still works.                   */
static string defaultPath()
{
  struct passwd *pw = getpwuid(getuid());
  string home;
  string user = "SHARED";

  if (pw != 0 && pw->pw_name != 0 && pw->pw_name[0] != '\0') {
    user = pw->pw_name;
  }
  if (pw != 0 && pw->pw_dir != 0 && pw->pw_dir[0] != '\0') {
    home = pw->pw_dir;
  }
  if (!home.empty()) {
    string cand = home + "/calendar.dat";
    FILE  *t    = fopen(cand.c_str(), "a");

    if (t != 0) {
      fclose(t);
      return cand;
    }
  }
  return "/tmp/cal_" + user + ".dat";
}

static string sharedPath()
{
  const char *envp = getenv("CALSHARE");

  if (envp != 0 && *envp != '\0') {
    return string(envp);
  }
  return "/home/calshared/office.dat";
}

static int zonedNum(const char *p, int len)
{
  char b[8];

  if (len > 7) {
    len = 7;
  }
  memcpy(b, p, (size_t)len);
  b[len] = '\0';
  return atoi(b);
}

#ifdef __OS400__
/* Double apostrophes so free text is safe inside a CL literal.     */
static string clQuote(const string &s)
{
  string out;
  size_t i;

  for (i = 0; i < s.length(); i++) {
    out += s[i];
    if (s[i] == '\'') {
      out += '\'';
    }
  }
  return out;
}
#endif

static bool sendMsgToUser(const string &usr, const string &txt)
{
#ifdef __OS400__
  string cmd = "SNDMSG MSG('" + clQuote(txt) + "') TOUSR("
             + usr + ")";
  return system(cmd.c_str()) == 0;
#else
  FILE *f = fopen("sent_msgs.txt", "a");

  if (f != 0) {
    fprintf(f, "TO %s: %s\n", usr.c_str(), txt.c_str());
    fclose(f);
  }
  return usr != "BADUSER";
#endif
}

/* "09:00     Weekly standup  (office)(weekly)" style line          */
static string eventLine(const Event &e)
{
  string ln = timeText(e.hhmm) + "  " + e.text;

  if (e.shared == 1) {
    ln += "  (office)";
  }
  if (e.freq != 'O') {
    ln += "  (";
    ln += freqWord(e.freq);
    ln += ")";
  }
  return ln;
}

static bool indOn(int n)
{
  return g_ind[n - 1] == '1';
}

static void clearInd()
{
  memset(g_ind, '0', sizeof(g_ind));
}

/* Write a format, wait for input. Returns false on hard I/O error.  */
static bool screen(const char *fmt, void *outb, size_t outsz,
                   void *inb, size_t insz)
{
  clearInd();
  _Rformat(g_dsp, (char *)fmt);
  _Rwrite(g_dsp, outb, outsz);
  if (insz > 0) {
    memset(inb, ' ', insz);
  }
  _Rreadn(g_dsp, inb, insz, __DFT);
  return true;
}

/* The office cat. Lives in the corner, wags its tail every time  */
/* anyone presses a key, blinks now and then. Morale critical.     */
static int g_catFrame = 0;
static int g_catNap   = 0;

static void catArt(string art[6])
{
  int  f     = g_catFrame % 4;
  bool blink = (g_catFrame % 7 == 6);
  bool flick = (g_catFrame % 11 == 10);

  if (g_catNap) {
    art[0] = "         Zz";
    art[1] = "   /\\_/\\ z";
    art[2] = "  ( -.- )";
    art[3] = "  =(   )=";
    art[4] = "  (       )";
    art[5] = "  (_______)";
    return;
  }

  art[0] = flick ? "   /|_/\\" : "   /\\_/\\";
  art[1] = blink ? "  ( -.- )" : "  ( o.o )";
  art[2] = "  =( - )=";
  art[3] = "  /     \\";
  if (f == 0) {
    art[4] = " |       |  /";
    art[5] = " (__)_(__)_/";
  } else if (f == 2) {
    art[4] = " |       |";
    art[5] = " (__)_(__)__\\";
  } else {
    art[4] = " |       |";
    art[5] = " (__)_(__)___";
  }
}

static void writeCat(MainOut &o)
{
  string cat[6];

  catArt(cat);
  put(o.cat1, 14, cat[0]);
  put(o.cat2, 14, cat[1]);
  put(o.cat3, 14, cat[2]);
  put(o.cat4, 14, cat[3]);
  put(o.cat5, 14, cat[4]);
  put(o.cat6, 14, cat[5]);
}

/* Timed read for MAIN. Writes the record, then waits. If the wait   */
/* times out (no key within WAITRCD seconds) we advance the cat and  */
/* rewrite, then wait again. A real keystroke returns normally.      */
/* On any error we fall back to a single blocking read so the app    */
/* can never hang on an unsupported feature.                         */
#ifndef IDLE_NAPAFTER
#define IDLE_NAPAFTER 30    /* idle wags before the cat naps        */
#endif

/* If the timed read ever misbehaves, this trips and every later    */
/* display falls back to plain blocking reads. The app cannot hang  */
/* or crash on the animation feature.                               */
static int g_idleBroken = 0;
static int g_idleTicks  = 0;   /* timed-read timeouts seen, ever   */

static bool anyIndOn()
{
  int i;

  for (i = 0; i < 99; i++) {
    if (g_ind[i] == '1') {
      return true;
    }
  }
  return false;
}

static bool anyInput(const MainIn &in)
{
  const char *p = (const char *)&in;
  size_t      i;

  for (i = 0; i < sizeof(MainIn); i++) {
    if (p[i] != ' ' && p[i] != '0' && p[i] != '\0') {
      return true;
    }
  }
  return false;
}

static void mainScreen(MainOut &o, MainIn &in)
{
#if IDLE_CAT
  _RIOFB_T *fb;
  int       ticks = 0;

  if (g_idleBroken) {
    screen("MAIN", &o, sizeof(o), &in, sizeof(in));
    return;
  }

  clearInd();
  _Rformat(g_dsp, (char *)"MAIN");
  _Rwrite(g_dsp, &o, sizeof(o));       /* INVITE arms a timed read */

  for (;;) {
    errno = 0;
    memset(&in, ' ', sizeof(in));
    fb = _Rreadindv(g_dsp, &in, sizeof(in), __DFT);

    if (fb == 0) {
      g_idleBroken = 1;
      screen("MAIN", &o, sizeof(o), &in, sizeof(in));
      return;
    }

    /* Evidence of a real keystroke: data came back, or a function */
    /* key set an indicator, or a field holds typed characters.    */
    if (fb->num_bytes > 0 || anyIndOn() || anyInput(in)) {
      return;
    }

    /* Otherwise: the wait timed out. Wag. The nap bounds this     */
    /* loop, so even an instantly-returning read cannot spin.      */
    ticks++;
    g_idleTicks++;
    if (ticks >= IDLE_NAPAFTER) {
      g_catNap = 1;
      writeCat(o);
      g_catNap = 0;
      g_ind[54] = '1';               /* 55: PUTOVR, cat only      */
      _Rformat(g_dsp, (char *)"MAIN");
      _Rwrite(g_dsp, &o, sizeof(o));
      clearInd();
      memset(&in, ' ', sizeof(in));
      fb = _Rreadn(g_dsp, &in, sizeof(in), __DFT);
      if (fb == 0) {
        g_idleBroken = 1;
        screen("MAIN", &o, sizeof(o), &in, sizeof(in));
      }
      return;
    }

    g_catFrame++;
    writeCat(o);
    g_ind[54] = '1';                 /* 55 on: PUTOVR write sends  */
    _Rformat(g_dsp, (char *)"MAIN"); /* only the OVRDTA cat       */
    _Rwrite(g_dsp, &o, sizeof(o));   /* fields - cursor, typed    */
    clearInd();                      /* input, grid all untouched */
  }
#else
  screen("MAIN", &o, sizeof(o), &in, sizeof(in));
#endif
}

/* ----------------------------------------------------------------- */
/*  SCREEN BUILDERS                                                   */
/* ----------------------------------------------------------------- */

static string headerLine(const char *scr, const char *title)
{
  int    y, m, d;
  char   buf[80];
  string s;
  size_t pad;

  todayIs(&y, &m, &d);
  s = scr;
  pad = (39 > s.length() + (strlen(title) / 2))
      ? 39 - s.length() - (strlen(title) / 2) : 1;
  s += string(pad, ' ');
  s += title;
  sprintf(buf, "%d/%02d/%04d", m, d, y);
  while (s.length() + strlen(buf) < 77) {
    s += ' ';
  }
  s += buf;
  return s;
}

static void buildMain(MainOut &o, int cy, int cm,
                      int sy, int sm, int sd, const string &msg)
{
  char buf[80];
  int  first = dayOfWeek(cy, cm, 1);
  int  last  = daysInMonth(cy, cm);
  int  ty, tm, td, d, row, col, n, i;
  int  idx[64];

  memset(&o, ' ', sizeof(o));
  memcpy(o.csrpos, "0000", 4);
  g_catFrame++;              /* at minimum, wag once per redraw    */
  todayIs(&ty, &tm, &td);

  put(o.hdr1, 78, headerLine("CALMAIN", "Calendar /400"));

  writeCat(o);

  sprintf(buf, "%s %d", MONTHNAME[cm], cy);
  put(o.mtitle, 40, string(buf));

  put(o.dayhdr, 42, "  Su    Mo    Tu    We    Th    Fr    Sa  ");

  {
    char *gr[6];

    gr[0] = o.grid1; gr[1] = o.grid2; gr[2] = o.grid3;
    gr[3] = o.grid4; gr[4] = o.grid5; gr[5] = o.grid6;
    for (row = 0; row < 6; row++) {
      memset(gr[row], ' ', 42);
    }
    for (d = 1; d <= last; d++) {
      char cell[16];
      char mark = (cy == ty && cm == tm && d == td) ? '>' : ' ';
      char flag = dayHasEvent(cy, cm, d) ? '*' : ' ';

      row = (first + d - 1) / 7;
      col = (first + d - 1) % 7;
      sprintf(cell, " %c%2d%c ", mark, d, flag);
      memcpy(&gr[row][col * 6], cell, 6);
    }
  }

  sprintf(buf, "Events for %s:", dateText(sy, sm, sd).c_str());
  put(o.evh, 40, string(buf));

  n = eventsFor(sy, sm, sd, idx, 5);
  for (i = 0; i < 5; i++) {
    if (i < n) {
      put(o.evt[i], 74, eventLine(g_ev[idx[i]]));
    } else if (i == 0 && n == 0) {
      put(o.evt[i], 74, "  nothing scheduled");
    }
  }

  put(o.msgl, 74, msg);
  put(o.seldt, 12, "");
  put(o.fkey1, 78,
      "F3=Exit F4=Find F6=Add F7/F8=Month F9=Week "
      "F10=Today F11=Year F12=Print");
}

static void buildDay(DayOut &o, int y, int m, int d,
                     int *idx, int *pn, const string &msg)
{
  char buf[80];
  int  iy, wk, i, n;

  memset(&o, ' ', sizeof(o));
  put(o.dhdr, 78, headerLine("CALDAY", "Day at a Glance"));

  sprintf(buf, "%s, %s %d, %d",
          DAYNAME[dayOfWeek(y, m, d)], MONTHNAME[m], d, y);
  put(o.dtitle, 60, string(buf));

  wk = isoWeek(y, m, d, &iy);   /* keep out of the sprintf call:  */
  sprintf(buf, "Day %d of the year, ISO week %d of %d",
          dayOfYear(y, m, d), wk, iy);   /* arg order is undefined */
  put(o.dinfo, 60, string(buf));

  put(o.colhdr, 40, "Opt  Time      Description   (4=Delete)");

  n = eventsFor(y, m, d, idx, 10);
  *pn = n;
  for (i = 0; i < 10; i++) {
    if (i < n) {
      put(o.dl[i], 64, eventLine(g_ev[idx[i]]));
    } else if (i == 0 && n == 0) {
      put(o.dl[i], 64, "nothing scheduled - F6 to add");
    }
  }

  put(o.dmsg, 74, msg);
  put(o.dfkey, 78,
      "F6=Add  F7/F8=Day  F9=Send to user  F12=Back to month");
}

static void buildAdd(AddOut &o, const string &dt, const string &tm,
                     const string &fq, const string &un,
                     const string &sh, const string &ds,
                     const string &msg)
{
  memset(&o, ' ', sizeof(o));
  put(o.ahdr, 78, headerLine("CALADD", "Add an Event"));
  put(o.adate, 12, dt);
  put(o.atime, 5, tm);
  put(o.afreq, 1, fq);
  put(o.auntil, 12, un);
  put(o.ashare, 1, sh);
  put(o.adesc, 60, ds);
  put(o.amsg, 74, msg);
  put(o.afkey, 78,
      "Enter=Save  F12=Cancel   Office events appear for everyone");
}

/* 21 character wide month block, 8 lines. */
static void monthBlock(int y, int m, string out[8])
{
  char   buf[32];
  int    first = dayOfWeek(y, m, 1);
  int    last  = daysInMonth(y, m);
  int    d, col, line;
  string title;
  size_t pad;

  sprintf(buf, "%s %d", MONTHNAME[m], y);
  title = buf;
  pad = (21 > title.length()) ? (21 - title.length()) / 2 : 0;
  out[0] = string(pad, ' ') + title;
  out[1] = "Su Mo Tu We Th Fr Sa";
  for (line = 2; line < 8; line++) {
    out[line] = "";
  }
  line = 2;
  for (col = 0; col < first; col++) {
    out[line] += "   ";
  }
  for (d = 1; d <= last; d++) {
    sprintf(buf, "%2d ", d);
    out[line] += buf;
    col = (first + d - 1) % 7;
    if (col == 6 && d < last) {
      line++;
    }
  }
  for (line = 0; line < 8; line++) {
    while (out[line].length() < 21) {
      out[line] += ' ';
    }
  }
}

static void buildYear(YearOut &o, int y, int half)
{
  string blk[3][8];
  char   buf[40];
  int    band, m, ln;

  memset(&o, ' ', sizeof(o));
  o.yhid[0] = ' ';
  put(o.yhdr, 78, headerLine("CALYEAR", "Year at a Glance"));
  sprintf(buf, "%d - %s", y,
          (half == 0) ? "January to June" : "July to December");
  put(o.ytitle, 40, string(buf));

  for (band = 0; band < 2; band++) {
    for (m = 0; m < 3; m++) {
      monthBlock(y, half * 6 + band * 3 + m + 1, blk[m]);
    }
    for (ln = 0; ln < 8; ln++) {
      string row = blk[0][ln] + "  " + blk[1][ln] + "  " + blk[2][ln];
      put(o.yl[band * 8 + ln], 66, row);
    }
  }
  put(o.yfkey, 78,
      "F7=Back six months  F8=Ahead six months  F12=Back to month");
}

/* ----------------------------------------------------------------- */
/*  PRINT - month grid and events to QSYSPRT, standard report style  */
/* ----------------------------------------------------------------- */

/* System identity for the report header. On the box these come     */
/* from the QWCRNETA and QUSRJOBI APIs (OS linkage program calls);  */
/* off the box we simulate. Failures degrade to blanks, not crashes:*/
/* the error code asks the API to report rather than throw.         */

struct SysInfo {
  string sysName;
  string jobName;
  string jobUser;
  string jobNbr;
};

#ifdef __OS400__
extern "OS" {
  void QUSRJOBI(void *rcvr, int rcvrLen, void *fmt,
                void *qualJob, void *intJobId, void *errCode);
  void QWCRNETA(void *rcvr, int rcvrLen, int nAttrs,
                void *attrNames, void *errCode);
}
#endif

#ifdef __OS400__
static string blankTrim(const char *p, int len)
{
  int end = len;
  int beg = 0;

  while (end > 0 && (p[end - 1] == ' ' || p[end - 1] == '\0')) {
    end--;
  }
  while (beg < end && p[beg] == ' ') {
    beg++;
  }
  return string(p + beg, (size_t)(end - beg));
}
#endif

static int g_netaBA = -1;   /* QWCRNETA bytes-available, for CATDEBUG */

static void getSysInfo(SysInfo &si)
{
  si.sysName = "";
  si.jobName = "";
  si.jobUser = "";
  si.jobNbr  = "";
#ifdef __OS400__
  {
    char rc[16];
    char rcv[256];
    char names[10];
    int  ba, bp, dlen;

    memset(rc, 0, sizeof(rc));
    bp = 16;
    memcpy(rc, &bp, 4);
    memset(rcv, 0, sizeof(rcv));
    memcpy(names, "SYSNAME   ", 10);
    QWCRNETA(rcv, (int)sizeof(rcv), 1, names, rc);
    memcpy(&ba, rc + 4, 4);
    g_netaBA = ba;
    if (ba == 0) {
      memcpy(&dlen, rcv + 16, 4);
      if (dlen > 0 && dlen <= 8) {
        si.sysName = blankTrim(rcv + 20, dlen);
      }
    }
  }
  {
    char rc[16];
    char rcv[200];
    char fmt[8];
    char qj[26];
    char iid[16];
    int  ba, bp;

    memset(rc, 0, sizeof(rc));
    bp = 16;
    memcpy(rc, &bp, 4);
    memset(rcv, 0, sizeof(rcv));
    memcpy(fmt, "JOBI0100", 8);
    memset(qj, ' ', sizeof(qj));
    qj[0] = '*';
    memset(iid, ' ', sizeof(iid));
    QUSRJOBI(rcv, (int)sizeof(rcv), fmt, qj, iid, rc);
    memcpy(&ba, rc + 4, 4);
    if (ba == 0) {
      si.jobName = blankTrim(rcv + 8, 10);
      si.jobUser = blankTrim(rcv + 18, 10);
      si.jobNbr  = blankTrim(rcv + 28, 6);
    }
  }
#else
  si.sysName = "LOCALSIM";
  si.jobName = "QPADEV000B";
  si.jobUser = "TESTER";
  si.jobNbr  = "123456";
#endif
  if (si.jobUser.empty()) {
    struct passwd *pw = getpwuid(getuid());

    if (pw != 0 && pw->pw_name != 0) {
      si.jobUser = pw->pw_name;
    }
  }
}

/* QSYSPRT pages are 66 lines; body stops at 60 like any overflow   */
/* line, the rest is padded so the next page starts at the top.     */
static const int PAGELEN = 66;
static const int BODYEND = 60;

static string padTo(const string &s, size_t n)
{
  string out = s;

  while (out.length() < n) {
    out += ' ';
  }
  return out;
}

struct PrintCtl {
  _RFILE *pf;
  int     line;
  int     page;
  SysInfo si;
  string  subtitle;
};

static void prtRaw(PrintCtl &pc, const string &s)
{
  char   rec[132];
  size_t i;

  for (i = 0; i < 132; i++) {
    rec[i] = (i < s.length()) ? s[i] : ' ';
  }
  _Rwrite(pc.pf, rec, 132);
  pc.line++;
}

static void prtHeader(PrintCtl &pc)
{
  time_t     t  = time(0);
  struct tm *lt = localtime(&t);
  char       buf[132];
  char       stamp[40];
  string     ln;

  pc.page++;

  ln = padTo("CALFULL", 24);
  ln += "C A L E N D A R   / 4 0 0";
  ln = padTo(ln, 66);
  sprintf(buf, "Page %4d", pc.page);
  ln += buf;
  prtRaw(pc, ln);

  if (lt != 0) {
    sprintf(stamp, "%d/%02d/%02d  %02d:%02d:%02d",
            lt->tm_mon + 1, lt->tm_mday, (lt->tm_year + 1900) % 100,
            lt->tm_hour, lt->tm_min, lt->tm_sec);
  } else {
    strcpy(stamp, "");
  }
  sprintf(buf, "System: %-8s   Job: %s/%s/%s",
          pc.si.sysName.c_str(), pc.si.jobNbr.c_str(),
          pc.si.jobUser.c_str(), pc.si.jobName.c_str());
  ln = padTo(string(buf), 58);
  ln += stamp;
  prtRaw(pc, ln);

  prtRaw(pc, pc.subtitle);
  prtRaw(pc, string(75, '-'));
  prtRaw(pc, "");
}

static void prtLine(PrintCtl &pc, const string &s)
{
  if (pc.line >= BODYEND) {
    while (pc.line < PAGELEN) {
      prtRaw(pc, "");
    }
    pc.line = 0;
    prtHeader(pc);
  }
  prtRaw(pc, s);
}

static bool dayHasEvF(int y, int m, int d, bool off, bool per)
{
  int i;

  for (i = 0; i < g_nev; i++) {
    if (!eventOn(g_ev[i], y, m, d)) {
      continue;
    }
    if (g_ev[i].shared == 1 && !off) {
      continue;
    }
    if (g_ev[i].shared == 0 && !per) {
      continue;
    }
    return true;
  }
  return false;
}

/* Print one centered month grid (title, day names, weeks).         */
static void prtGrid(PrintCtl &pc, int gy, int gm,
                    bool off, bool per)
{
  const int IND = 16;              /* centers 42 cols in 75        */
  char   buf[80];
  int    first = dayOfWeek(gy, gm, 1);
  int    last  = daysInMonth(gy, gm);
  int    ty, tm, td, d, col;
  string row;
  string title;
  size_t pad;

  todayIs(&ty, &tm, &td);

  sprintf(buf, "%s %d", MONTHNAME[gm], gy);
  title = buf;
  pad = (75 > title.length()) ? (75 - title.length()) / 2 : 0;
  prtLine(pc, string(pad, ' ') + title);
  prtLine(pc, "");
  prtLine(pc, string((size_t)IND, ' ')
              + "  Su    Mo    Tu    We    Th    Fr    Sa");

  row = "";
  for (col = 0; col < first; col++) {
    row += "      ";
  }
  for (d = 1; d <= last; d++) {
    char cell[16];
    char mark = (gy == ty && gm == tm && d == td) ? '>' : ' ';
    char flag = dayHasEvF(gy, gm, d, off, per) ? '*' : ' ';

    sprintf(cell, " %c%2d%c ", mark, d, flag);
    row += cell;
    col = (first + d - 1) % 7;
    if (col == 6 || d == last) {
      prtLine(pc, string((size_t)IND, ' ') + row);
      row = "";
    }
  }
  prtLine(pc, "");
  prtLine(pc, string((size_t)IND, ' ')
              + "  > = today   * = has events");
  prtLine(pc, "");
}

static bool printRange(long fromS, long toS, bool grid,
                       bool off, bool per, bool cat, int *count)
{
  PrintCtl pc;
  char     buf[120];
  int      fy, fm, fd, ty2, tm2, td2;
  long     serial;
  int      printed = 0;

  civilFromDays(fromS, &fy, &fm, &fd);
  civilFromDays(toS, &ty2, &tm2, &td2);

  pc.pf = _Ropen("*LIBL/QSYSPRT", "wr");
  if (pc.pf == 0) {
    return false;
  }
  pc.line = 0;
  pc.page = 0;
  getSysInfo(pc.si);

  if (fy == ty2 && fm == tm2 && fd == 1 &&
      td2 == daysInMonth(ty2, tm2)) {
    sprintf(buf, "Monthly calendar and events  -  %s %d",
            MONTHNAME[fm], fy);
  } else {
    sprintf(buf, "Events %d/%d/%d through %d/%d/%d",
            fm, fd, fy, tm2, td2, ty2);
  }
  pc.subtitle = buf;
  prtHeader(pc);

  if (cat) {
    /* the office cat, rendered once, sitting on the report */
    prtLine(pc, "        /\\_/\\");
    prtLine(pc, "       ( o.o )");
    prtLine(pc, "       =( - )=     Calendar /400  -  printed with");
    prtLine(pc, "       /     \\    care by the office cat.");
    prtLine(pc, "      |       |");
    prtLine(pc, "      (__)_(__)___");
    prtLine(pc, "");
  }

  if (grid) {
    int gy = fy;
    int gm = fm;

    for (;;) {
      prtGrid(pc, gy, gm, off, per);
      if (gy == ty2 && gm == tm2) {
        break;
      }
      gm++;
      if (gm > 12) {
        gm = 1;
        gy++;
      }
    }
  }

  sprintf(buf, "Events %d/%d/%d through %d/%d/%d",
          fm, fd, fy, tm2, td2, ty2);
  prtLine(pc, string(buf));
  prtLine(pc, "------------------------------------------");

  for (serial = fromS; serial <= toS; serial++) {
    int y, m, d, n, i;
    int idx[10];
    bool dayShown = false;

    civilFromDays(serial, &y, &m, &d);
    n = eventsFor(y, m, d, idx, 10);
    for (i = 0; i < n; i++) {
      Event &e = g_ev[idx[i]];

      if (e.shared == 1 && !off) {
        continue;
      }
      if (e.shared == 0 && !per) {
        continue;
      }
      if (!dayShown) {
        prtLine(pc, "");
        sprintf(buf, "%s, %s %d, %d",
                DAYNAME[dayOfWeek(y, m, d)], MONTHNAME[m], d, y);
        prtLine(pc, string(buf));
        dayShown = true;
      }
      prtLine(pc, "    " + eventLine(e));
      printed++;
    }
  }
  if (printed == 0) {
    prtLine(pc, "");
    prtLine(pc, "    nothing scheduled in this range");
  }
  prtLine(pc, "");
  sprintf(buf, "%d event(s) printed.", printed);
  prtLine(pc, string(buf));

  _Rclose(pc.pf);
  if (count != 0) {
    *count = printed;
  }
  return true;
}

/* ----------------------------------------------------------------- */
/*  SCREEN LOOPS                                                      */
/* ----------------------------------------------------------------- */

static bool g_done = false;

static void addLoop(int py, int pm, int pd, string *outMsg)
{
  AddOut o;
  AddIn  in;
  string dt = dateText(py, pm, pd);
  string tm = "";
  string fq = "O";
  string un = "";
  string sh = "N";
  string ds = "";
  string msg = "";

  for (;;) {
    int  y, m, d, hhmm;
    int  ny = 0, nm = 0, nd = 0;
    char f;
    string shu;

    buildAdd(o, dt, tm, fq, un, sh, ds, msg);
    screen("ADDEV", &o, sizeof(o), &in, sizeof(in));

    if (indOn(3) || indOn(12)) {
      *outMsg = "Add cancelled.";
      return;
    }

    dt = get(in.adate, 12);
    tm = get(in.atime, 5);
    fq = get(in.afreq, 1);
    un = get(in.auntil, 12);
    sh = get(in.ashare, 1);
    ds = get(in.adesc, 60);

    if (!parseDate(dt, &y, &m, &d)) {
      msg = "That date is not valid. Try 8/25/2026 or 20260825.";
      continue;
    }
    if (!parseTime(tm, &hhmm)) {
      msg = "That time is not valid. Use HHMM, 24 hour clock.";
      continue;
    }
    f = fq.empty() ? 'O' : normFreq(fq[0]);
    if (!fq.empty() && f == 'O' &&
        toupper((unsigned char)fq[0]) != 'O') {
      msg = "Repeat must be O, D, K, W, M or Y.";
      continue;
    }
    if (!un.empty()) {
      if (f == 'O') {
        msg = "Repeat until only makes sense with a repeat code.";
        continue;
      }
      if (!parseDate(un, &ny, &nm, &nd)) {
        msg = "The until date is not valid.";
        continue;
      }
      if (daysFromCivil(ny, nm, nd) < daysFromCivil(y, m, d)) {
        msg = "The until date is before the start date.";
        continue;
      }
    }
    shu = upperOf(sh);
    if (!shu.empty() && shu != "Y" && shu != "N") {
      msg = "Office wide must be Y or N.";
      continue;
    }
    if (ds.empty()) {
      msg = "Type a description.";
      continue;
    }
    if (g_nev >= MAXEVENTS) {
      msg = "Event table is full.";
      continue;
    }

    g_ev[g_nev].y      = y;
    g_ev[g_nev].m      = m;
    g_ev[g_nev].d      = d;
    g_ev[g_nev].hhmm   = hhmm;
    g_ev[g_nev].freq   = f;
    g_ev[g_nev].uy     = ny;
    g_ev[g_nev].um     = nm;
    g_ev[g_nev].ud     = nd;
    g_ev[g_nev].shared = (shu == "Y") ? 1 : 0;
    strncpy(g_ev[g_nev].text, ds.c_str(), TEXTLEN - 1);
    g_ev[g_nev].text[TEXTLEN - 1] = '\0';
    g_nev++;

    {
      int rc = saveEvents();

      if (rc == 0) {
        *outMsg = "Added: " + ds;
      } else if (rc & 2) {
        *outMsg = "Added, but the OFFICE file did not save - "
                  "check /home/calshared.";
      } else {
        *outMsg = "Added, but your personal file did not save.";
      }
    }
    return;
  }
}

/* ---- week at a glance ---- */

static void buildWeek(WeekOut &o, long startSerial)
{
  char buf[100];
  int  y, m, d, ty, tm, td, iy;
  int  day, i, n;
  int  idx[10];

  memset(&o, ' ', sizeof(o));
  o.whid[0] = ' ';
  put(o.whdr, 78, headerLine("CALWEEK", "Week at a Glance"));

  civilFromDays(startSerial, &y, &m, &d);
  sprintf(buf, "Week of %s, %s %d, %d   (ISO week %d)",
          DAYNAME[dayOfWeek(y, m, d)], MONTHNAME[m], d, y,
          isoWeek(y, m, d, &iy));
  put(o.wtitle, 60, string(buf));

  todayIs(&ty, &tm, &td);

  for (day = 0; day < 7; day++) {
    string top, bot;

    civilFromDays(startSerial + day, &y, &m, &d);
    sprintf(buf, "%-9s %d/%d", DAYNAME[dayOfWeek(y, m, d)], m, d);
    top = buf;
    if (y == ty && m == tm && d == td) {
      top += "   <-- today";
    }
    n = eventsFor(y, m, d, idx, 10);
    if (n == 0) {
      bot = "    -";
    } else {
      for (i = 0; i < n; i++) {
        Event &e = g_ev[idx[i]];
        string piece;

        if (e.hhmm >= 0) {
          sprintf(buf, "%02d:%02d ", e.hhmm / 100, e.hhmm % 100);
          piece = buf;
        }
        piece += e.text;
        if (e.shared == 1) {
          piece += "(o)";
        }
        if (!bot.empty()) {
          piece = "   " + piece;
        } else {
          piece = "    " + piece;
        }
        if (bot.length() + piece.length() > 71) {
          bot += " +";
          break;
        }
        bot += piece;
      }
    }
    put(o.wl[day * 2],     74, top);
    put(o.wl[day * 2 + 1], 74, bot);
  }
  put(o.wfkey, 78,
      "F7=Prev week  F8=Next week  F12=Back to month");
}

static void weekLoop(int y, int m, int d)
{
  WeekOut o;
  WeekIn  in;
  long    start = daysFromCivil(y, m, d) - dayOfWeek(y, m, d);

  while (!g_done) {
    buildWeek(o, start);
    screen("WEEKVW", &o, sizeof(o), &in, sizeof(in));

    if (indOn(3) || indOn(12)) {
      return;
    }
    if (indOn(7)) {
      start -= 7;
      continue;
    }
    if (indOn(8)) {
      start += 7;
      continue;
    }
    return;
  }
}

/* ---- find events by text ---- */

static void srchLoop()
{
  SrchOut o;
  SrchIn  in;
  string  needle = "";
  string  msg = "Type part of a description and press Enter.";

  while (!g_done) {
    int i, hits, shown;

    memset(&o, ' ', sizeof(o));
    put(o.shdr, 78, headerLine("CALFIND", "Find Events"));
    put(o.sneedle, 30, needle);
    put(o.scolh, 60,
        "Starts      Time       Repeat     Description");

    hits = 0;
    shown = 0;
    if (!needle.empty()) {
      string up = upperOf(needle);

      for (i = 0; i < g_nev; i++) {
        string hay = upperOf(string(g_ev[i].text));

        if (hay.find(up) == string::npos) {
          continue;
        }
        hits++;
        if (shown < 12) {
          char buf[100];

          sprintf(buf, "%-11s %-10s %-10s %.34s%s",
                  dateText(g_ev[i].y, g_ev[i].m, g_ev[i].d).c_str(),
                  timeText(g_ev[i].hhmm).c_str(),
                  freqWord(g_ev[i].freq), g_ev[i].text,
                  (g_ev[i].shared == 1) ? " (office)" : "");
          put(o.sl[shown], 74, string(buf));
          shown++;
        }
      }
      if (hits == 0) {
        msg = "No matches.";
      } else if (hits > shown) {
        char buf[80];

        sprintf(buf, "%d match(es), showing the first %d.",
                hits, shown);
        msg = buf;
      } else {
        char buf[80];

        sprintf(buf, "%d match(es).", hits);
        msg = buf;
      }
    }
    put(o.smsg, 74, msg);
    put(o.sfkey, 78, "Enter=Search  F12=Back to month");
    msg = "";

    screen("SRCH", &o, sizeof(o), &in, sizeof(in));

    if (indOn(3) || indOn(12)) {
      return;
    }
    needle = get(in.sneedle, 30);
  }
}

/* ---- print options menu ---- */

static char ynOf(const string &s, char dft)
{
  char c;

  if (s.empty()) {
    return dft;
  }
  c = (char)toupper((unsigned char)s[0]);
  if (c == 'Y' || c == 'N') {
    return c;
  }
  return '?';
}

static void prtMenuLoop(int cy, int cm, string *outMsg)
{
  PrtOut o;
  PrtIn  in;
  string fr = dateText(cy, cm, 1);
  string to = dateText(cy, cm, daysInMonth(cy, cm));
  string gr = "Y";
  string of = "Y";
  string pe = "Y";
  string ca = "Y";
  string msg = "Enter prints. Dates accept 8/25/2026 or 20260825.";

  for (;;) {
    int  fy, fm, fd, ty, tm, td;
    long fs, ts;
    char g, f2, p2, c2;
    int  printed = 0;

    memset(&o, ' ', sizeof(o));
    put(o.phdr, 78, headerLine("CALPRT", "Print Options"));
    put(o.pfrom, 12, fr);
    put(o.pto, 12, to);
    put(o.pgrid, 1, gr);
    put(o.poff, 1, of);
    put(o.pper, 1, pe);
    put(o.pcat, 1, ca);
    put(o.pmsg, 74, msg);
    put(o.pfkey, 78, "Enter=Print  F12=Cancel");
    msg = "";

    screen("PRTMNU", &o, sizeof(o), &in, sizeof(in));

    if (indOn(3) || indOn(12)) {
      *outMsg = "Print cancelled.";
      return;
    }

    fr = get(in.pfrom, 12);
    to = get(in.pto, 12);
    gr = get(in.pgrid, 1);
    of = get(in.poff, 1);
    pe = get(in.pper, 1);
    ca = get(in.pcat, 1);

    if (fr.empty()) {
      fr = dateText(cy, cm, 1);
    }
    if (to.empty()) {
      to = dateText(cy, cm, daysInMonth(cy, cm));
    }
    if (!parseDate(fr, &fy, &fm, &fd)) {
      msg = "The from date is not valid.";
      continue;
    }
    if (!parseDate(to, &ty, &tm, &td)) {
      msg = "The to date is not valid.";
      continue;
    }
    fs = daysFromCivil(fy, fm, fd);
    ts = daysFromCivil(ty, tm, td);
    if (ts < fs) {
      msg = "The to date is before the from date.";
      continue;
    }
    if (ts - fs > 370) {
      msg = "That range is over a year. Keep it under 371 days.";
      continue;
    }
    g  = ynOf(gr, 'Y');
    f2 = ynOf(of, 'Y');
    p2 = ynOf(pe, 'Y');
    c2 = ynOf(ca, 'Y');
    if (g == '?' || f2 == '?' || p2 == '?' || c2 == '?') {
      msg = "The Y/N options take Y, N, or blank.";
      continue;
    }
    if (f2 == 'N' && p2 == 'N') {
      msg = "Office and personal both N would print nothing.";
      continue;
    }

    if (printRange(fs, ts, g == 'Y', f2 == 'Y', p2 == 'Y',
                   c2 == 'Y', &printed)) {
      char b2[80];

      sprintf(b2, "Printed %d event(s) - see WRKSPLF, file QSYSPRT.",
              printed);
      *outMsg = b2;
    } else {
      *outMsg = "Could not open printer file QSYSPRT.";
    }
    return;
  }
}

/* ---- send this date to another user's message queue ---- */

static void sendLoop(int y, int m, int d, string *outMsg)
{
  SendOut o;
  SendIn  in;
  string  usr = "";
  string  note = "";
  string  msg = "";
  int     idx[10];
  int     n;
  char    buf[100];

  n = eventsFor(y, m, d, idx, 10);

  for (;;) {
    size_t i;
    bool   okname;
    string sender = "someone";
    string text;

    memset(&o, ' ', sizeof(o));
    put(o.nhdr, 78, headerLine("CALSEND", "Send a Date"));
    sprintf(buf, "Sending %s, %s %d, %d  (%d event(s) that day)",
            DAYNAME[dayOfWeek(y, m, d)], MONTHNAME[m], d, y, n);
    put(o.ninfo, 74, string(buf));
    put(o.nuser, 10, usr);
    put(o.nnote, 50, note);
    put(o.nmsg, 74, msg);
    put(o.nfkey, 78,
        "Enter=Send to their message queue  F12=Cancel");
    msg = "";

    screen("SENDU", &o, sizeof(o), &in, sizeof(in));

    if (indOn(3) || indOn(12)) {
      *outMsg = "Send cancelled.";
      return;
    }

    usr  = upperOf(get(in.nuser, 10));
    note = get(in.nnote, 50);

    if (usr.empty()) {
      msg = "Type a user profile name.";
      continue;
    }
    okname = true;
    for (i = 0; i < usr.length(); i++) {
      char c = usr[i];

      if (!isalnum((unsigned char)c) &&
          c != '_' && c != '.' && c != '$' && c != '#' && c != '@') {
        okname = false;
      }
    }
    if (!okname) {
      msg = "That does not look like a user profile name.";
      continue;
    }

    {
      struct passwd *pw = getpwuid(getuid());

      if (pw != 0 && pw->pw_name != 0) {
        sender = upperOf(string(pw->pw_name));
      }
    }
    sprintf(buf, "CALENDAR from %s: please note %s, %s %d, %d",
            sender.c_str(), DAYNAME[dayOfWeek(y, m, d)],
            MONTHNAME[m], d, y);
    text = buf;
    if (!note.empty()) {
      text += " - " + note;
    }

    if (sendMsgToUser(usr, text)) {
      *outMsg = "Sent to " + usr + "'s message queue.";
    } else {
      *outMsg = "Send failed - is " + usr + " a real user profile?";
    }
    return;
  }
}

static void dayLoop(int y, int m, int d)
{
  DayOut o;
  DayIn  in;
  int    idx[10];
  int    n;
  string msg = "";

  while (!g_done) {
    int  i;
    long serial;

    buildDay(o, y, m, d, idx, &n, msg);
    msg = "";
    screen("DAYVW", &o, sizeof(o), &in, sizeof(in));

    if (indOn(3) || indOn(12)) {
      return;
    }
    if (indOn(6)) {
      addLoop(y, m, d, &msg);
      continue;
    }
    if (indOn(9)) {
      sendLoop(y, m, d, &msg);
      continue;
    }
    if (indOn(7) || indOn(8)) {
      serial = daysFromCivil(y, m, d) + (indOn(8) ? 1 : -1);
      civilFromDays(serial, &y, &m, &d);
      continue;
    }

    /* Enter: act on the Opt column */
    for (i = 0; i < 10; i++) {
      string op = upperOf(get(in.opt[i], 2));

      if (op.empty()) {
        continue;
      }
      if (i >= n) {
        msg = "There is no event on that line.";
        break;
      }
      if (op == "4") {
        int k = idx[i];
        int j;

        msg = "Deleted: " + string(g_ev[k].text);
        for (j = k; j < g_nev - 1; j++) {
          g_ev[j] = g_ev[j + 1];
        }
        g_nev--;
        if (saveEvents() != 0) {
          msg = "Deleted, but a data file did not save.";
        }
        break;              /* indexes shifted - rebuild the list */
      }
      msg = "Only option 4 (Delete) is supported.";
      break;
    }
  }
}

static void yearLoop(int y)
{
  YearOut o;
  YearIn  in;
  int     half = 0;

  while (!g_done) {
    buildYear(o, y, half);
    screen("YEARVW", &o, sizeof(o), &in, sizeof(in));

    if (indOn(3) || indOn(12)) {
      return;
    }
    if (indOn(7)) {
      half--;
      if (half < 0) { half = 1; y--; }
      continue;
    }
    if (indOn(8)) {
      half++;
      if (half > 1) { half = 0; y++; }
      continue;
    }
    return;                 /* F12 or Enter goes back */
  }
}

/* ----------------------------------------------------------------- */
/*  MAIN                                                              */
/* ----------------------------------------------------------------- */

int main()
{
  MainOut o;
  MainIn  in;
  int     cy, cm;           /* month being shown       */
  int     sy, sm, sd;       /* selected / focused day  */
  string  msg = "";
  const char *envp;

  envp = getenv("CALFILE");
  g_path   = (envp && *envp) ? string(envp) : defaultPath();
  g_shpath = sharedPath();
  loadEvents();

  g_dsp = _Ropen(DSPFNAME, "ar+, indicators=y");
  if (g_dsp == 0) {
    printf("Cannot open display file %s.\n", DSPFNAME);
    printf("Is CALDSP created and in your library list?\n");
    return 1;
  }
  _Rindara(g_dsp, g_ind);

  todayIs(&sy, &sm, &sd);
  cy = sy;
  cm = sm;
  msg = "Tip: put the cursor on a day and press Enter to open it.";

  while (!g_done) {
    string typed;
    int    y, m, d;

    buildMain(o, cy, cm, sy, sm, sd, msg);
    msg = "";
    mainScreen(o, in);

    if (indOn(3)) {
      break;
    }
    if (indOn(7)) {
      cm--;
      if (cm < 1) { cm = 12; cy--; }
      continue;
    }
    if (indOn(8)) {
      cm++;
      if (cm > 12) { cm = 1; cy++; }
      continue;
    }
    if (indOn(4)) {
      srchLoop();
      continue;
    }
    if (indOn(5)) {
      continue;                       /* refresh */
    }
    if (indOn(9)) {
      weekLoop(sy, sm, sd);
      continue;
    }
    if (indOn(10)) {
      todayIs(&sy, &sm, &sd);
      cy = sy;
      cm = sm;
      continue;
    }
    if (indOn(11)) {
      yearLoop(cy);
      continue;
    }
    if (indOn(6)) {
      addLoop(sy, sm, sd, &msg);
      continue;
    }
    if (indOn(12)) {
      prtMenuLoop(cy, cm, &msg);
      continue;
    }

    /* Enter: typed date wins, then cursor position, then the   */
    /* currently selected day.                                   */
    typed = get(in.seldt, 12);
    if (upperOf(typed) == "MEOW") {
      msg = "The cat acknowledges you. It will remember this.";
      continue;
    }
    if (upperOf(typed) == "CATDEBUG") {
      char dbuf[80];

      sprintf(dbuf,
              "Cat: %d idle timeouts, %d frames, fallback=%s, neta=%d",
              g_idleTicks, g_catFrame,
              g_idleBroken ? "YES" : "no", g_netaBA);
      msg = dbuf;
      continue;
    }
    if (typed.empty()) {
      string fld = get(in.csrfld, 10);

      if (fld.length() == 5 && fld.compare(0, 4, "GRID") == 0 &&
          fld[4] >= '1' && fld[4] <= '6') {
        int grow  = fld[4] - '0';          /* which grid line 1..6 */
        int cpos  = zonedNum(in.csrpos, 4); /* offset in field, 1+ */
        int first = dayOfWeek(cy, cm, 1);
        int last  = daysInMonth(cy, cm);
        int day   = (grow - 1) * 7 + (cpos - 1) / 6 - first + 1;

        if (day >= 1 && day <= last) {
          sy = cy;
          sm = cm;
          sd = day;
          dayLoop(sy, sm, sd);
        } else {
          msg = "No date under the cursor.";
        }
      } else {
        dayLoop(sy, sm, sd);
      }
      continue;
    }
    if (parseDate(typed, &y, &m, &d)) {
      sy = y; sm = m; sd = d;
      cy = y; cm = m;
      dayLoop(sy, sm, sd);
    } else {
      msg = "Not a valid date. Try 8/25/2026, 20260825, or blank.";
    }
  }

  _Rclose(g_dsp);
  saveEvents();
  return 0;
}
