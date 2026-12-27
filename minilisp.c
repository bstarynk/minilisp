// This software is in the public domain.
// improved in 2026 by Basile Starynkevitch, 92340 Bourg-la-Reine, France
// <basile@starynkevitch.net>

#define _GNU_SOURCE 1
#include <assert.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdio_ext.h>
#include <stdlib.h>
#include <stdalign.h>
#include <string.h>
#include <limits.h>
#include <sys/mman.h>
#include <unistd.h>
#include <errno.h>
#include <dlfcn.h>
#include <unistr.h>
#include <pthread.h>
#include <unictype.h>
#include <backtrace.h>
#include <gnu/libc-version.h>

#ifndef SHORT_GIT
#error SHORT_GIT should be a string defined in compilation command
#endif

extern const char short_git[];
const char short_git[] = SHORT_GIT;

extern void error_at (const char *fun, const char *fil, int lin, char *fmt, ...)
  __attribute__((noreturn, format (printf, 4, 5)));
void error_at (const char *fun, const char *fil, int lin, char *fmt, ...)
  __attribute__((noreturn, format (printf, 4, 5)));
#define ERROR(...) error_at(__FUNCTION__, __FILE__, __LINE__, ##__VA_ARGS__)

extern void warning_at (const char *fun, const char *fil, int lin, char *fmt, ...)
  __attribute__((format (printf, 4, 5)));
#define WARNING(...) warning_at(__FUNCTION__, __FILE__, __LINE__, ##__VA_ARGS__)

extern int main (int, char **);
//#define USE_RPS_BACKTRACE 1
/// our rps_ functions are copied from github.com/RefPerSys/refpersys-in-c
extern int64_t rps_prime_of_index (int ix);
extern int rps_index_of_prime (int64_t n);
extern int64_t rps_prime_above (int64_t n);
extern int64_t rps_prime_below (int64_t n);
extern int rps_print_encoded_string (FILE *outf, const char *str);
extern pthread_t rps_main_thread_handle;
// return the number of UTF8 glyphs, computing some hash into phash if
// it is not null
extern int utf_hash_length (uint32_t *phash, const char *str);

extern const char *prog_getarg (int rank);
extern int prog_argcount (void);
extern struct backtrace_state *rps_backtrace_common_state;
struct backtrace_state *rps_backtrace_common_state;
/// nearly copied from Ian Lance Taylor's libbacktrace/print.c
/// see https://github.com/ianlancetaylor/libbacktrace
struct rps_print_backtrace_data_st
{
  struct backtrace_state *state;
  FILE *f;
};
extern void rps_backtrace_print (struct backtrace_state *state, int skip, FILE *f);
extern void rps_backtrace_error_cb (void *data, const char *msg, int errnum);

void
error_at (const char *fun, const char *fil, int lin, char *fmt, ...)
{
  va_list ap;
  fprintf (stderr, "%s:%d:%s ERROR ", fil, lin, fun ? fun : "?");
  va_start (ap, fmt);
  vfprintf (stderr, fmt, ap);
  fprintf (stderr, "\n");
  va_end (ap);
  fflush (NULL);
  if (rps_backtrace_common_state && pthread_self () == rps_main_thread_handle)
    {
      rps_backtrace_print (rps_backtrace_common_state, 1, stderr);
      fflush (NULL);
    }
  exit (1);
}                               /* end error_at */

void
warning_at (const char *fun, const char *fil, int lin, char *fmt, ...)
{
  va_list ap;
  fprintf (stderr, "%s:%d:%s WARNING ", fil, lin, fun ? fun : "?");
  va_start (ap, fmt);
  vfprintf (stderr, fmt, ap);
  fprintf (stderr, "\n");
  va_end (ap);
  fflush (NULL);
  if (rps_backtrace_common_state && pthread_self () == rps_main_thread_handle)
    {
      rps_backtrace_print (rps_backtrace_common_state, 1, stderr);
      fflush (NULL);
    }
}                               /* end warning_at */

/* Print one level of a backtrace.  */
static int
rps_printbt_callback (void *data, uintptr_t pc, const char *filename,
                      int lineno, const char *function)
{
  struct rps_print_backtrace_data_st *pdata
    = (struct rps_print_backtrace_data_st *) data;

  const char *funame = function;
  char nambuf[80];
  memset (nambuf, 0, sizeof (nambuf));
  if (funame)
    {
      fprintf (pdata->f, "0x%lx %s\n", (unsigned long) pc, funame);
    }
  else                          /* no funame */
    {
      Dl_info di;
      memset (&di, 0, sizeof (di));
      if (dladdr ((void *) pc, &di))
        {
          if (di.dli_sname)
            {
              fprintf (pdata->f, "0x%lx @%s+%#lx\n",
                       (unsigned long) pc, di.dli_sname,
                       (char *) pc - (char *) di.dli_saddr);
            }
          else if (di.dli_fname)
            {
              fprintf (pdata->f, "0x%lx @@%s+%#lx\n",
                       (unsigned long) pc, basename (di.dli_fname),
                       (char *) pc - (char *) di.dli_fbase);
            }
          else
            fprintf (pdata->f, "0x%lx ?-?\n", (unsigned long) pc);
        }
      else
        fprintf (pdata->f, "0x%lx ???\n", (unsigned long) pc);
    }
  if (filename)
    fprintf (pdata->f, "\t%s:%d\n", basename (filename), lineno);
  return 0;
}                               /* end rps_printbt_callback */

/* Print errors to stderr.  */

static void
rps_errorbt_callback (void *data_
                      __attribute__((unused)), const char *msg, int errnum)
{
  //  struct print_data_BM *pdata = (struct print_data_BM *) data;

  //if (pdata->state->filename != NULL)
  //  fprintf (stderr, "%s: ", pdata->state->filename);
  if (errnum > 0)
    WARNING ("libbacktrace:: %s (%s)", msg, strerror (errnum));
  else
    WARNING ("libbacktrace: %s", msg);
  fflush (stderr);
}                               /* end rps_errorbt_callback   */

void
rps_backtrace_print (struct backtrace_state *state, int skip, FILE *f)
{
  struct rps_print_backtrace_data_st data;
  memset (&data, 0, sizeof (data));
  pthread_t selfth = pthread_self ();
  if (selfth != rps_main_thread_handle)
    {
      char thname[32];
      memset (thname, 0, sizeof (thname));
      int notok = pthread_getname_np (selfth, thname, sizeof (thname) - 2);
      if (!notok)
        fprintf (f, "[backtrace from non main thread %s]\n", thname);
      return;
    };
  data.state = state;
  data.f = f;
  backtrace_full (state, skip + 1, rps_printbt_callback,
                  rps_errorbt_callback, (void *) &data);
}                               /* end rps_backtrace_print */


int
rps_print_encoded_string (FILE *outf, const char *str)
{
  if (!str)
    return 0;
  if (!outf)
    return 0;
  if (feof (outf))
    return -1;
  size_t ln = strlen (str);
  const char *ends = str + ln;
  assert (u8_check ((const uint8_t *) str, ln) == NULL);
  const char *pc = str;
  const char *nextp = NULL;
  for (; *pc; pc = nextp)
    {
      nextp = NULL;
      ucs4_t uc = 0;
      int bylen = u8_mbtouc (&uc, (const uint8_t *) pc, ends - pc);
      assert (bylen > 0 && bylen <= 6); // UTF8 glyphs need at most six bytes
      if (bylen > 0)
        nextp = pc + bylen;
      switch (uc)
        {
        case '\"':
          if (fputs ("\\\"", outf) < 0)
            return -1;
          ln += 2;
          break;
        case '\'':
          if (fputs ("\\'", outf) < 0)
            return -1;
          ln += 2;
          break;
        case '\\':
          if (fputs ("\\\\", outf) < 0)
            return -1;
          ln += 2;
          break;
        case '\n':
          if (fputs ("\\n", outf) < 0)
            return -1;
          ln += 2;
          break;
        case '\r':
          if (fputs ("\\r", outf) < 0)
            return -1;
          ln += 2;
          break;
        case '\t':
          if (fputs ("\\t", outf) < 0)
            return -1;
          ln += 2;
          break;
        case '\v':
          if (fputs ("\\v", outf) < 0)
            return -1;
          ln += 2;
          break;
        case '\f':
          if (fputs ("\\f", outf) < 0)
            return -1;
          ln += 2;
          break;
        case '\b':
          if (fputs ("\\b", outf) < 0)
            return -1;
          ln += 2;
          break;
        case '\e':
          if (fputs ("\\e", outf) < 0)
            return -1;
          ln += 2;
          break;
        default:
          if (uc < 127 && isprint ((char) uc))
            {
              if (fputc ((char) uc, outf) < 0)
                return -1;
              ln += 1;
            }
          else if (uc_is_cntrl (uc))
            {
              if ((uc & 0xff) == uc)
                {
                  int co = fprintf (outf, "\\x%02x", (int) uc);
                  if (co < 4)
                    return -1;
                  ln += co;
                }
              else if ((uc & 0xffff) == uc)
                {
                  int co = fprintf (outf, "\\X%04x", (int) uc);
                  if (co < 6)
                    return -1;
                  ln += co;
                }
              else
                {
                  int co = fprintf (outf, "\\u%06x", (int) uc);
                  if (co < 8)
                    return -1;
                  ln += co;
                }

            }
          else                  /* end if uc was a UTF8 control character */
            {
              char cbuf[16];
              memset (cbuf, 0, sizeof (cbuf));
              assert (bylen > 0 && bylen < (int) sizeof (cbuf));
              strncpy (cbuf, pc, bylen);
              int lc = fputs (cbuf, outf);
              if (lc < 0)
                return -1;
              ln += lc;
            }
          break;
        }
    }
  return ln;
}                               /* end rps_print_encoded_string */

int
utf_hash_length (uint32_t *phash, const char *str)
{
  int utfcount = 0;
  if (phash)
    *phash = 0;
  if (!str)
    return 0;
  uint32_t h = 0;
  size_t ln = strlen (str);
  const char *ends = str + ln;
  if (u8_check ((const uint8_t *) str, ln) != NULL)
    return -1;
  const char *pc = str;
  const char *nextp = NULL;
  for (; *pc; pc = nextp)
    {
      nextp = NULL;
      ucs4_t uc = 0;
      int bylen = u8_mbtouc (&uc, (const uint8_t *) pc, ends - pc);
      if (bylen < 0)
        return -1;
      assert (bylen > 0 && bylen <= 6); // UTF8 glyphs need at most six bytes
      if (bylen > 0)
        nextp = pc + bylen;
      else
        return -1;
      utfcount++;
      if (phash)
        h = (h * 17) ^ ((uc * 31) + (utfcount & 0xffff));
    };
  if (phash)
    {
      if (h == 0)
        *phash = (ln & 0xff) + 3;
      else
        *phash = h;
    }
  return utfcount;
}                               /* end utf_hash_length */

// A zero-terminated array of primes, gotten with something similar to :
//  primesieve  2 32000000000 -p | awk '($1>p+p/10){print $1, ","; p=$1}' | indent | fmt
static const int64_t rps_primes_tab[] = { 2, 3,
  5, 7, 11, 13, 17, 19, 23, 29, 37, 41, 47, 53, 59, 67, 79, 89, 101, 113,
  127, 149, 167, 191, 211, 233, 257, 283, 313, 347, 383, 431, 479, 541,
  599, 659, 727, 809, 907, 1009, 1117, 1229, 1361, 1499, 1657, 1823, 2011,
  2213, 2437, 2683, 2953, 3251, 3581, 3943, 4339, 4783, 5273, 5801, 6389,
  7039, 7753, 8537, 9391, 10331, 11369, 12511, 13763, 15149, 16673, 18341,
  20177, 22229, 24469, 26921, 29629, 32603, 35869, 39461, 43411, 47777,
  52561, 57829, 63617, 69991, 76991, 84691, 93169, 102497, 112757, 124067,
  136481, 150131, 165161, 181693, 199873, 219871, 241861, 266051, 292661,
  321947, 354143, 389561, 428531, 471389, 518533, 570389, 627433, 690187,
  759223, 835207, 918733, 1010617, 1111687, 1222889, 1345207, 1479733,
  1627723, 1790501, 1969567, 2166529, 2383219, 2621551, 2883733, 3172123,
  3489347, 3838283, 4222117, 4644329, 5108767, 5619667, 6181639, 6799811,
  7479803, 8227787, 9050599, 9955697, 10951273, 12046403, 13251047,
  14576161, 16033799, 17637203, 19400929, 21341053, 23475161, 25822679,
  28404989, 31245491, 34370053, 37807061, 41587807, 45746593, 50321261,
  55353391, 60888739, 66977621, 73675391, 81042947, 89147249, 98061979,
  107868203, 118655027, 130520531, 143572609, 157929907, 173722907,
  191095213, 210204763, 231225257, 254347801, 279782593, 307760897,
  338536987, 372390691, 409629809, 450592801, 495652109, 545217341,
  599739083, 659713007, 725684317, 798252779, 878078057, 965885863,
  1062474559, 1168722059, 1285594279, 1414153729, 1555569107, 1711126033,
  1882238639, 2070462533, 2277508787, 2505259681, 2755785653, 3031364227,
  3334500667, 3667950739, 4034745863, 4438220467, 4882042547, 5370246803,
  5907271567, 6497998733, 7147798607, 7862578483, 8648836363, 9513720011,
  10465092017, 11511601237, 12662761381, 13929037523, 15321941293,
  16854135499, 18539549051, 20393503969, 22432854391, 24676139909,
  27143753929, 29858129341,
  0
};

extern int get_escape_sequence (const char **ps, bool instring, bool *badseq);

const unsigned rps_nb_primes_in_tab =
  sizeof (rps_primes_tab) / sizeof (rps_primes_tab[0]) - 1;

int64_t
rps_prime_of_index (int ix)
{
  if (ix >= 0 && ix <= (int) rps_nb_primes_in_tab)
    return rps_primes_tab[ix];
  else
    return 0;
}                               /* end rps_prime_of_index */

int
rps_index_of_prime (int64_t n)
{
  if (n <= 1)
    return -1;
  if (n == 2)
    return 0;
  int lo = 0, hi = rps_nb_primes_in_tab;
  while (lo + 7 < hi)
    {
      int md = (lo + hi) / 2;
      if (rps_primes_tab[md] > n)
        hi = md;
      else if (rps_primes_tab[md] == n)
        return md;
      else
        lo = md;
    };
  for (int ix = lo; ix < hi; ix++)
    if (rps_primes_tab[ix] == n)
      return ix;
  return -1;
}                               /* end rps_index_of_prime */

int64_t
rps_prime_above (int64_t n)
{
  int lo = 0, hi = rps_nb_primes_in_tab;
  while (lo + 7 < hi)
    {
      int md = (lo + hi) / 2;
      if (rps_primes_tab[md] > n)
        hi = md;
      else
        lo = md;
    };
  if (hi < (int) rps_nb_primes_in_tab - 1)
    hi++;
  for (int ix = lo; ix < hi; ix++)
    if (rps_primes_tab[ix] > n)
      return rps_primes_tab[ix];
  WARNING ("rps_prime_above %ld failure", (long) n);
  if (rps_backtrace_common_state)
    {
      rps_backtrace_print (rps_backtrace_common_state, 1, stderr);
    }
  fflush (stderr);
  return 0;
}                               /* end rps_prime_above */

pthread_t rps_main_thread_handle;

void
rps_backtrace_error_cb (void *data __attribute__((unused)),
                        const char *msg, int errnum)
{
#warning rps_backtrace_error_cb needs a lot of improvement
  WARNING ("Minilisp Backtrace Error #%d: %s", errnum, msg);
}

int64_t
rps_prime_below (int64_t n)
{
  int lo = 0, hi = rps_nb_primes_in_tab;
  if (n <= 2)
    return 0;
  while (lo + 7 < hi)
    {
      int md = (lo + hi) / 2;
      if (rps_primes_tab[md] > n)
        hi = md;
      else
        lo = md;
    };
  if (hi < (int) rps_nb_primes_in_tab - 1)
    hi++;
  for (int ix = hi; ix >= lo; ix--)
    if (rps_primes_tab[ix] < n)
      return rps_primes_tab[ix];
  WARNING ("rps_prime_below %ld failure", (long) n);
  if (rps_backtrace_common_state)
    {
      rps_backtrace_print (rps_backtrace_common_state, 1, stderr);
    }
  fflush (stderr);
  return 0;
}                               /* end rps_prime_below */


//======================================================================
// Lisp objects
//======================================================================

// The Lisp object type
enum
{
  // Regular objects visible from the user
  TINT = 1,
  TCELL,
  TSTRING,
  TSYMBOL,
  TVECTOR,
  TPRIMITIVE,
  TFUNCTION,
  TMACRO,
  TENV,
  // The marker that indicates the object has been moved to other location by GC. The new location
  // can be found at the forwarding pointer. Only the functions to do garbage collection set and
  // handle the object of this type. Other functions will never see the object of this type.
  TMOVED,
  // Const objects. They are statically allocated and will never be managed by GC.
  TTRUE,
  TNIL,
  TDOT,
  TCPAREN,
  T__LAST
};


struct Obj;
typedef struct Obj Obj;
struct symbol_st
{
  uint32_t sym_hash;
  uint32_t sym_num;
};
struct string_st
{
  uint32_t str_hash;
  const char str_bytes[sizeof (void *)];
};
struct vector_st
{
  uint32_t vec_size;
  Obj *vec_data[];
};

extern const char **symbol_names;       /* array of strdup-ed strings */
const char **symbol_names;
extern uint32_t nb_symbols;     /* counted number of symbols */
uint32_t nb_symbols;
extern uint32_t length_symbols; /* allocated length of symbol_names */
uint32_t length_symbols;


static void initialize_symbols (void);

// Typedef for the primitive function
typedef struct Obj *Primitive (void *root, struct Obj **env, struct Obj **args);

// The object type
typedef struct Obj
{
  // The first word of the object represents the type of the object. Any code that handles object
  // needs to check its type first, then access the following union members.
  int type;

  // The total size of the object, including "type" field, this field, the contents, and the
  // padding at the end of the object.
  int size;

  // Object values.
  union
  {
    // Int
    intptr_t value;
    // Cell
    struct
    {
      struct Obj *car;
      struct Obj *cdr;
    };
    // String
    struct string_st str;
    // Symbol
    struct symbol_st sy;
    // Vector
    struct vector_st vec;
    // Primitive
    Primitive *fn;
    // Function or Macro
    struct
    {
      struct Obj *params;
      struct Obj *body;
      struct Obj *env;
    };
    // Environment frame. This is a linked list of association lists
    // containing the mapping from symbols to their value.
    struct
    {
      struct Obj *vars;
      struct Obj *up;
    };
    // Forwarding pointer
    void *moved;
  };                            /* end union */
} Obj;

// Constants
static Obj *True = &(Obj)
{.type = TTRUE };

static Obj *Nil = &(Obj)
{.type = TNIL };

static Obj *Dot = &(Obj)
{.type = TDOT };

static Obj *Cparen = &(Obj)
{.type = TCPAREN };

// The list containing all symbols. Such data structure is traditionally called the "obarray", but I
// avoid using it as a variable name as this is an array of lists.
#define SYMB_TABLE_LEN 32
static Obj *Symb_Table[SYMB_TABLE_LEN];

static Obj *TypeSymb_Table[T__LAST];
//======================================================================
// Memory management
//======================================================================

// The size of the heap in byte
#define MEMORY_SIZE (32<<20)    /*was 65536 bytes now 32 megabytes */

// The pointer pointing to the beginning of the current heap
static void *memory;

// The pointer pointing to the beginning of the old heap
static void *from_space;

// The number of bytes allocated from the heap
static size_t mem_nused = 0;

// Flags to debug GC
static bool gc_running = false;
static bool debug_gc = false;
static bool always_gc = false;

static void gc (void *root);

// Currently we are using Cheney's copying GC algorithm, with which the available memory is split
// into two halves and all objects are moved from one half to another every time GC is invoked. That
// means the address of the object keeps changing. If you take the address of an object and keep it
// in a C variable, dereferencing it could cause SEGV because the address becomes invalid after GC
// runs.
//
// In order to deal with that, all access from C to Lisp objects will go through two levels of
// pointer dereferences. The C local variable is pointing to a pointer on the C stack, and the
// pointer is pointing to the Lisp object. GC is aware of the pointers in the stack and updates
// their contents with the objects' new addresses when GC happens.
//
// The following is a macro to reserve the area in the C stack for the pointers. The contents of
// this area are considered to be GC root.
//
// Be careful not to bypass the two levels of pointer indirections. If you create a direct pointer
// to an object, it'll cause a subtle bug. Such code would work in most cases but fails with SEGV if
// GC happens during the execution of the code. Any code that allocates memory may invoke GC.

#define ROOT_END ((void *)-1)

#define ADD_ROOT(size)                          \
    void *root_ADD_ROOT_[size + 2];             \
    root_ADD_ROOT_[0] = root;                   \
    for (int i = 1; i <= size; i++)             \
        root_ADD_ROOT_[i] = NULL;               \
    root_ADD_ROOT_[size + 1] = ROOT_END;        \
    root = root_ADD_ROOT_

#define DEFINE1(var1)                           \
    ADD_ROOT(1);                                \
    Obj **var1 = (Obj **)(root_ADD_ROOT_ + 1)

#define DEFINE2(var1, var2)                     \
    ADD_ROOT(2);                                \
    Obj **var1 = (Obj **)(root_ADD_ROOT_ + 1);  \
    Obj **var2 = (Obj **)(root_ADD_ROOT_ + 2)

#define DEFINE3(var1, var2, var3)               \
    ADD_ROOT(3);                                \
    Obj **var1 = (Obj **)(root_ADD_ROOT_ + 1);  \
    Obj **var2 = (Obj **)(root_ADD_ROOT_ + 2);  \
    Obj **var3 = (Obj **)(root_ADD_ROOT_ + 3)

#define DEFINE4(var1, var2, var3, var4)         \
    ADD_ROOT(4);                                \
    Obj **var1 = (Obj **)(root_ADD_ROOT_ + 1);  \
    Obj **var2 = (Obj **)(root_ADD_ROOT_ + 2);  \
    Obj **var3 = (Obj **)(root_ADD_ROOT_ + 3);  \
    Obj **var4 = (Obj **)(root_ADD_ROOT_ + 4)


#define DEFINE5(var1, var2, var3, var4, var5)   \
    ADD_ROOT(5);                                \
    Obj **var1 = (Obj **)(root_ADD_ROOT_ + 1);  \
    Obj **var2 = (Obj **)(root_ADD_ROOT_ + 2);  \
    Obj **var3 = (Obj **)(root_ADD_ROOT_ + 3);  \
    Obj **var4 = (Obj **)(root_ADD_ROOT_ + 4);  \
    Obj **var5 = (Obj **)(root_ADD_ROOT_ + 5);


extern struct Obj *make_env (void *root, Obj **vars, Obj **up);

extern struct Obj *make_vector (void *root, Obj **listelem);

extern struct Obj *make_varg_vector (void *root, unsigned n, ...);


// Round up the given value to a multiple of size. Size must be a power of 2. It adds size - 1
// first, then zero-ing the least significant bits to make the result a multiple of size. I know
// these bit operations may look a little bit tricky, but it's efficient and thus frequently used.
static inline size_t
roundup (size_t var, size_t size)
{
  return (var + size - 1) & ~(size - 1);
}

// Allocates memory block. This may start GC if we don't have enough memory.
static Obj *
alloc (void *root, int type, size_t size)
{
  // The object must be large enough to contain a pointer for the forwarding pointer. Make it
  // larger if it's smaller than that.
  size = roundup (size, sizeof (void *));

  // Add the size of the type tag and size fields.
  size += offsetof (Obj, value);

  // Round up the object size to the nearest alignment boundary, so that the next object will be
  // allocated at the proper alignment boundary. Currently we align the object at the same
  // boundary as the pointer.
  size = roundup (size, sizeof (void *));

  // If the debug flag is on, allocate a new memory space to force all the existing objects to
  // move to new addresses, to invalidate the old addresses. By doing this the GC behavior becomes
  // more predictable and repeatable. If there's a memory bug that the C variable has a direct
  // reference to a Lisp object, the pointer will become invalid by this GC call. Dereferencing
  // that will immediately cause SEGV.
  if (always_gc && !gc_running)
    gc (root);

  // Otherwise, run GC only when the available memory is not large enough.
  if (!always_gc && MEMORY_SIZE < mem_nused + size)
    gc (root);

  // Terminate the program if we couldn't satisfy the memory request. This can happen if the
  // requested size was too large or the from-space was filled with too many live objects.
  if (MEMORY_SIZE < mem_nused + size)
    ERROR ("Memory exhausted");

  // Allocate the object.
  Obj *obj = memory + mem_nused;
  obj->type = type;
  obj->size = size;
  mem_nused += size;
  return obj;
}

//======================================================================
// Garbage collector
//======================================================================

// Cheney's algorithm uses two pointers to keep track of GC status. At first both pointers point to
// the beginning of the to-space. As GC progresses, they are moved towards the end of the
// to-space. The objects before "scan1" are the objects that are fully copied. The objects between
// "scan1" and "scan2" have already been copied, but may contain pointers to the from-space. "scan2"
// points to the beginning of the free space.
static Obj *scan1;
static Obj *scan2;

// Moves one object from the from-space to the to-space. Returns the object's new address. If the
// object has already been moved, does nothing but just returns the new address.
static inline Obj *
forward (Obj *obj)
{
  // If the object's address is not in the from-space, the object is not managed by GC nor it
  // has already been moved to the to-space.
  ptrdiff_t offset = (uint8_t *) obj - (uint8_t *) from_space;
  if (offset < 0 || MEMORY_SIZE <= offset)
    return obj;

  // The pointer is pointing to the from-space, but the object there was a tombstone. Follow the
  // forwarding pointer to find the new location of the object.
  if (obj->type == TMOVED)
    return obj->moved;

  // Otherwise, the object has not been moved yet. Move it.
  Obj *newloc = scan2;
  memcpy (newloc, obj, obj->size);
  scan2 = (Obj *) ((uint8_t *) scan2 + obj->size);

  // Put a tombstone at the location where the object used to occupy, so that the following call
  // of forward() can find the object's new location.
  obj->type = TMOVED;
  obj->moved = newloc;
  return newloc;
}

static void *
alloc_semispace ()
{
  void *ad = mmap (NULL, MEMORY_SIZE, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANON, -1, 0);
  if (ad == MAP_FAILED)
    ERROR ("failed to mmap %d kilobytes\n", MEMORY_SIZE / 1024);
  return ad;
}

// Copies the root objects.
static void
forward_root_objects (void *root)
{
  for (int ix = 0; ix < SYMB_TABLE_LEN; ix++)
    Symb_Table[ix] = forward (Symb_Table[ix]);
  for (int ix = 0; ix < T__LAST; ix++)
    if (TypeSymb_Table[ix])
      TypeSymb_Table[ix] = forward (TypeSymb_Table[ix]);
  for (void **frame = root; frame; frame = *(void ***) frame)
    for (int i = 1; frame[i] != ROOT_END; i++)
      if (frame[i])
        frame[i] = forward (frame[i]);
}

// Implements Cheney's copying garbage collection algorithm.
// http://en.wikipedia.org/wiki/Cheney%27s_algorithm
static void
gc (void *root)
{
  assert (!gc_running);
  gc_running = true;

  // Allocate a new semi-space.
  from_space = memory;
  memory = alloc_semispace ();

  // Initialize the two pointers for GC. Initially they point to the beginning of the to-space.
  scan1 = scan2 = memory;

  // Copy the GC root objects first. This moves the pointer scan2.
  forward_root_objects (root);

  // Copy the objects referenced by the GC root objects located between scan1 and scan2. Once it's
  // finished, all live objects (i.e. objects reachable from the root) will have been copied to
  // the to-space.
  while (scan1 < scan2)
    {
      switch (scan1->type)
        {
        case TINT:
        case TSYMBOL:
        case TSTRING:
        case TPRIMITIVE:
          // Any of the above types does not contain a pointer to a GC-managed object.
          break;
        case TCELL:
          scan1->car = forward (scan1->car);
          scan1->cdr = forward (scan1->cdr);
          break;
        case TFUNCTION:
        case TMACRO:
          scan1->params = forward (scan1->params);
          scan1->body = forward (scan1->body);
          scan1->env = forward (scan1->env);
          break;
        case TENV:
          scan1->vars = forward (scan1->vars);
          scan1->up = forward (scan1->up);
          break;
        case TVECTOR:
          {
            for (unsigned ix = 0; ix < scan1->vec.vec_size; ix++)
              scan1->vec.vec_data[ix] = forward (scan1->vec.vec_data[ix]);
          }
          break;
        default:
          ERROR ("Bug: copy: unknown type %d", scan1->type);
        }
      scan1 = (Obj *) ((uint8_t *) scan1 + scan1->size);
    }

  // Finish up GC.
  munmap (from_space, MEMORY_SIZE);
  size_t old_nused = mem_nused;
  mem_nused = (size_t) ((uint8_t *) scan1 - (uint8_t *) memory);
  if (debug_gc)
    WARNING ("GC: %zu bytes out of %zu bytes copied.", mem_nused, old_nused);
  gc_running = false;
}

//======================================================================
// Constructors
//======================================================================

static Obj *
make_int (void *root, intptr_t value)
{
  Obj *r = alloc (root, TINT, sizeof (intptr_t));
  r->value = value;
  return r;
}

static Obj *
cons (void *root, Obj **car, Obj **cdr)
{
  Obj *cell = alloc (root, TCELL, sizeof (Obj *) * 2);
  cell->car = *car;
  cell->cdr = *cdr;
  return cell;
}

static Obj *
make_symbol (void *root, char *name)
{
  if (!name)
    return Nil;
  uint32_t h = 0;
  int l = utf_hash_length (&h, name);
  if (l < 0)
    return Nil;
  Obj *sym = alloc (root, TSYMBOL, sizeof (struct symbol_st));
  assert (nb_symbols < length_symbols);
  if (nb_symbols + 3 > length_symbols)
    {
      uint32_t newlen = (uint32_t) rps_prime_above (5 * nb_symbols / 4 + 3);
      assert (newlen > length_symbols);
      assert (newlen > nb_symbols);
      const char **newnames = calloc (newlen, sizeof (char *));
      if (!newnames)
        ERROR ("failed to reserve %d symbol names", newlen);
      for (int ix = 0; ix < (int) nb_symbols; ix++)
        newnames[ix] = symbol_names[ix];
      free (symbol_names);
      symbol_names = newnames;
      length_symbols = newlen;
    };
  sym->sy.sym_num = nb_symbols;
  symbol_names[nb_symbols] = strdup (name);
  sym->sy.sym_hash = (typeof (sym->sy.sym_hash)) h;
  nb_symbols++;
  return sym;
}                               /* end make_symbol */

static Obj *
make_string (void *root, const char *str)
{
  if (!str)
    return Nil;
  uint32_t h = 0;
  int l = utf_hash_length (&h, str);
  if (l < 0)
    return Nil;
  Obj *strval = alloc (root, TSTRING,
                       sizeof (Obj *) + roundup (l + 2, sizeof (void *)));
  strval->str.str_hash = h;
  strcpy ((char *) strval->str.str_bytes, str);
  return strval;
}

static Obj *
make_primitive (void *root, Primitive *fn)
{
  Obj *r = alloc (root, TPRIMITIVE, sizeof (Primitive *));
  r->fn = fn;
  return r;
}

static Obj *
make_function (void *root, Obj **env, int type, Obj **params, Obj **body)
{
  assert (type == TFUNCTION || type == TMACRO);
  Obj *r = alloc (root, type, sizeof (Obj *) * 3);
  r->params = *params;
  r->body = *body;
  r->env = *env;
  return r;
}

struct Obj *
make_env (void *root, Obj **vars, Obj **up)
{
  Obj *r = alloc (root, TENV, sizeof (Obj *) * 2);
  r->vars = *vars;
  r->up = *up;
  return r;
}

// Returns the length of the given list. -1 if it's not a proper list.
static int length (Obj *list);

struct Obj *
make_vector (void *root, Obj **listelem)
{
  int ln = -1;
  DEFINE3 (res, elem, lp);
  ln = length (*listelem);
  *res = alloc (root, TVECTOR, sizeof (Obj) + ln * sizeof (Obj *));
  (*res)->vec.vec_size = ln;
  for (int ix = 0; ix < ln; ix++)
    {
      (*res)->vec.vec_data[ix] = *elem = (*lp)->car;
      *lp = (*lp)->cdr;
    };
  return *res;
}


// Returns ((x . y) . a)
static Obj *
acons (void *root, Obj **x, Obj **y, Obj **a)
{
  DEFINE1 (cell);
  *cell = cons (root, x, y);
  return cons (root, cell, a);
}

//======================================================================
// Parser
//
// This is a hand-written recursive-descendent parser.
//======================================================================

#define SYMBOL_MAX_LEN 200
const char symbol_chars[] = "~!@#$%^&*-_=+:/?<>";

static Obj *read_expr (void *root, FILE *f);
static Obj *read_string (void *root, FILE *f);

static int
peek (FILE *f)
{
  int c = fgetc (f);
  ungetc (c, f);
  return c;
}

// Destructively reverses the given list.
static Obj *
reverse (Obj *p)
{
  Obj *ret = Nil;
  while (p != Nil)
    {
      Obj *head = p;
      p = p->cdr;
      head->cdr = ret;
      ret = head;
    }
  return ret;
}

// Skips the input until newline is found. Newline is one of \r, \r\n or \n.
static void
skip_line (FILE *f)
{
  for (;;)
    {
      int c = fgetc (f);
      if (c == EOF || c == '\n')
        return;
      if (c == '\r')
        {
          if (peek (f) == '\n')
            getchar ();
          return;
        }
    }
}

// Reads a list. Note that '(' has already been read.
static Obj *
read_list (void *root, FILE *f)
{
  DEFINE3 (obj, head, last);
  *head = Nil;
  for (;;)
    {
      *obj = read_expr (root, f);
      if (!*obj)
        ERROR ("Unclosed parenthesis");
      if (*obj == Cparen)
        return reverse (*head);
      if (*obj == Dot)
        {
          *last = read_expr (root, f);
          if (read_expr (root, stdin) != Cparen)
            ERROR ("Closed parenthesis expected after dot");
          Obj *ret = reverse (*head);
          (*head)->cdr = *last;
          return ret;
        }
      *head = cons (root, obj, head);
    }
}                               /* end read_list */

// May create a new symbol. If there's a symbol with the same name, it
// will not create a new symbol but return the existing one.
static Obj *
intern (void *root, char *name)
{
  if (!name)
    return Nil;
  uint32_t h = 0;
  int ulen = utf_hash_length (&h, name);
  if (ulen <= 0)
    ERROR ("invalid name '%s' to intern", name);
  int syix = h % SYMB_TABLE_LEN;
  for (Obj *p = Symb_Table[syix]; p && p != Nil; p = p->cdr)
    if (symbol_names[p->car->sy.sym_num]
        && strcmp (name, symbol_names[p->car->sy.sym_num]) == 0)
      return p->car;
  DEFINE1 (sym);
  *sym = make_symbol (root, name);
  Symb_Table[syix] = cons (root, sym, &Symb_Table[syix]);
  return *sym;
}

// Reader macro ' (single quote). It reads an expression and returns (quote <expr>).
static Obj *
read_quote (void *root, FILE *f)
{
  assert (f && __freadable (f));
  DEFINE2 (sym, tmp);
  *sym = intern (root, "quote");
  *tmp = read_expr (root, f);
  *tmp = cons (root, tmp, &Nil);
  *tmp = cons (root, sym, tmp);
  return *tmp;
}

static int
read_number (int val, FILE *f)
{
  assert (f && __freadable (f));
  while (isdigit (peek (f)))
    val = val * 10 + (fgetc (f) - '0');
  return val;
}

static Obj *
read_symbol (void *root, char c, FILE *f)
{
  assert (f && __freadable (f));
  char buf[SYMBOL_MAX_LEN + 1];
  memset (buf, 0, sizeof (buf));
  buf[0] = c;
  int len = 1;
  while (isalnum (peek (f)) || strchr (symbol_chars, peek (f)))
    {
      if (SYMBOL_MAX_LEN <= len)
        ERROR ("Symbol name too long");
      buf[len++] = getchar ();
    }
  buf[len] = '\0';
  return intern (root, buf);
}

static Obj *
read_expr (void *root, FILE *f)
{
  assert (f && __freadable (f));
  for (;;)
    {
      int c = fgetc (f);
      if (c == ' ' || c == '\n' || c == '\r' || c == '\t')
        continue;
      if (c == EOF)
        return NULL;
      if (c == ';')
        {
          skip_line (f);
          continue;
        }
      if (c == '(')
        return read_list (root, f);
      if (c == ')')
        return Cparen;
      if (c == '.')
        return Dot;
      if (c == '\'')
        return read_quote (root, f);
      if (isdigit (c))
        return make_int (root, read_number (c - '0', f));
      if (c == '-' && isdigit (peek (f)))
        return make_int (root, -read_number (0, f));
      if (isalpha (c) || strchr (symbol_chars, c))
        return read_symbol (root, c, f);
      if (c == '\"')
        return read_string (root, f);
      ERROR ("Don't know how to handle %c", c);
    }
}

/* Code borowed from nwcc.sourceforge.net file token.c */

/*
 * Function parses the escape sequence (following a backslash \ ...)
 * pointed to by *ps and returns the result. The instring argument
 * indicates whether the function is called on a string or character
 * constant. -1 is returned on failure (bad format.) On success the
 * *ps is updated.
 */
int
get_escape_sequence (const char **ps, bool instring, bool *badseq)
{
  int rc = -1;
  int pos = -1;
  *badseq = false;
  assert (ps != NULL);
  const char *s = *ps;
  if (isdigit ((unsigned char) *s))
    {
      /* Octal constant */
      if (s[0] == '0' && isdigit ((unsigned char) s[1]) == 0)
        {
          *ps = s + 1;
          /* Null constant '\0' */
          return 0;
        }
      if (s[0] == '0')
        ++s;
      if (sscanf (s, instring ? "%3o%n" : "%o%n",
                  (unsigned *) &rc, &pos) < 1 || pos < 0)
        {
          if (badseq)
            *badseq = true;
          WARNING ("bad escape sequence %s", s);
          return -1;
        }
      if (pos > 0)
        *ps = s + pos;
      return rc;
    }
  else if (tolower ((unsigned char) *s) == 'x')
    {
      /* Is hexadecimal constant */
      if (sscanf (s + 1, instring ? "%2x%n" : "%x%n", (unsigned *) &rc, &pos) < 1)
        {
          WARNING ("Invalid hexadecimal constant %s", s);
          if (badseq)
            *badseq = true;
          fflush (NULL);
          return -1;
        }
    }
  else if (*s == 'u')
    {
      if (sscanf (s + 1, "%u4x%n", (unsigned *) &rc, &pos) < 1 || pos <= 0)
        {
          WARNING ("Invalid hexadecimal escape %s", s);
          if (badseq)
            *badseq = true;
          fflush (NULL);
          return -1;
        }
      if (badseq)
        *badseq = false;

      *ps = s + pos + 1;
      return rc;
    }
  else if (*s == 'U')
    {
      if (sscanf (s + 1, "%u8x%n", (unsigned *) &rc, &pos) < 1 || pos <= 0)
        {
          WARNING ("Invalid hexadecimal escape %s", s);
          if (badseq)
            *badseq = true;
          fflush (NULL);
          return -1;
        }
      if (badseq)
        *badseq = false;

      *ps = s + pos + 1;
      return rc;
    }
  else
    {
      bool foundesc = false;
      /* Must be other escape sequence */
      static struct
      {
        char ch;
        char seq;
      } esc[] = {
        {'n', '\n'},
        {'r', '\r'},
        {'t', '\t'},
        {'v', '\v'},
        {'b', '\b'},
        {'a', '\a'},
        {'f', '\f'},
        {'Q', '\''},
        {'\\', '\\'},
        {'\'', '\''},
        {'\"', '\"'},
        {'\?', '\?'},
        {0, 0}
      };
      int i;
      for (i = 0; esc[i].ch != 0; ++i)
        {
          if (s[0] == esc[i].ch)
            {
              foundesc = true;
              rc = esc[i].seq;
              if (s[1] != 0 && !instring)
                {
                  if (s[1] != '\'')
                    {
                      WARNING ("Multiple characters "
                               "in character constant %s"
                               " - ignoring excess characters.", s);
                    }
                }
              break;
            }
        }
      if (esc[i].ch == 0)
        {
          if (s[0] == '%')
            {
              WARNING ("`\\%%' is not a valid escape in %s", s);
              if (badseq)
                *badseq = true;
              fflush (NULL);
              return -1;
            }
          else
            {
              WARNING ("Invalid escape sequence. %s\n", s);
              if (badseq)
                *badseq = true;
              fflush (NULL);
              return -1;
            }
        };
      if (!foundesc)
        {
          int minlen = 0;
          ucs4_t uc = 0;
          for (i = 0; i < 8 && s[i] != (char) 0; i++)
            minlen++;
          int clen = u8_mblen ((const uint8_t *) s, minlen);
          if (clen < 0)
            {
              WARNING ("Invalid UTF8 sequence. %.8s", s);
              if (badseq)
                *badseq = true;
              fflush (NULL);
              return -1;
            };
          int ulen = u8_mbtouc (&uc, (const uint8_t *) s, clen);
          if (ulen > 0 && uc_is_print (uc))
            {
              if (badseq)
                *badseq = false;
              *ps = s + ulen + 1;
              return uc;
            }
        }
    }

  if (!instring && (rc > UCHAR_MAX || rc < CHAR_MIN))
    {
      WARNING ("Literal out of character range. %s", s);
      if (badseq)
        *badseq = true;
      fflush (NULL);
      return -1;
    }
  rc = (char) rc;
  return rc;
}                               /* end get_escape_sequence */

/// the starting double-quote has been read by the caller
static Obj *
read_string (void *root, FILE *f)
{
  DEFINE1 (res);
  assert (f && __freadable (f));
  const int smallsiz = 256;
  char smallbuf[smallsiz];
  size_t rlen = 0;
  memset (smallbuf, 0, sizeof (smallbuf));
  char *buf = smallbuf;
  size_t bsiz = smallsiz;
  while (!feof (f))
    {
      if (rlen + 8 >= bsiz)
        {
          size_t newsiz = roundup (7 + rps_prime_above (5 * rlen / 4),
                                   2 * sizeof (void *));
          assert (newsiz > rlen + 6);
          char *newbuf = malloc (newsiz);
          if (!newbuf)
            ERROR ("read_string fail to malloc %zd bytes", newsiz);
          memset (newbuf, 0, newsiz);
          memcpy (newbuf, buf, rlen);
          free (buf);
          buf = newbuf;
          bsiz = newsiz;
        };
      char *curp = buf + rlen;
      int curc = 0;
      bool bad = false;
      int nbytes = 0;
      long endoff = 0;
      int c = -1;
      while (nbytes < 8)
        {
          curc = fgetc (f);
          if (!curc || curc == EOF || curc == '"')
            {
              endoff = ftell (f);
              break;
            };
          curp[nbytes++] = curc;
        };
      c = get_escape_sequence ((const char **) &curp, /*instring: */ true, &bad);
      if (!bad && curp && c)
        {
          rlen = curp - buf;
          fseek (f, endoff, SEEK_SET);
        };
    };
  *res = make_string (root, buf);
  if (buf != smallbuf)
    free (buf);
  return *res;
}                               /* end read_string */

// Prints the given object.
static void
print (Obj *obj, FILE *f)
{
  switch (obj->type)
    {
    case TCELL:
      fprintf (f, "(");
      for (;;)
        {
          print (obj->car, f);
          if (obj->cdr == Nil)
            break;
          if (obj->cdr->type != TCELL)
            {
              fprintf (f, " . ");
              print (obj->cdr, f);
              break;
            }
          fprintf (f, " ");
          obj = obj->cdr;
        }
      fprintf (f, ")");
      return;

#define CASE(type, ...)                         \
    case type:                                  \
      fprintf(f, __VA_ARGS__);                  \
        return
      CASE (TINT, "%ld", (long) obj->value);
      CASE (TSYMBOL, "%s", symbol_names[obj->sy.sym_num]);
    case TSTRING:
      fputc ('"', f);
      rps_print_encoded_string (f, obj->str.str_bytes);
      fputc ('"', f);
      return;
    case TVECTOR:
      {
        fprintf (f, "<vec%u: ", obj->vec.vec_size);
        for (unsigned ix = 0; ix < obj->vec.vec_size; ix++)
          {
            if (ix > 0)
              fputc (' ', f);
            print (obj->vec.vec_data[ix], f);
          };
        fprintf (f, ">");
      }
      return;
      CASE (TPRIMITIVE, "<primitive>");
      CASE (TFUNCTION, "<function>");
      CASE (TMACRO, "<macro>");
      CASE (TMOVED, "<moved>");
      CASE (TTRUE, "t");
      CASE (TNIL, "()");
#undef CASE
    default:
      ERROR ("Bug: print: Unknown tag type: %d", obj->type);
    }
}

// Returns the length of the given list. -1 if it's not a proper list.
static int
length (Obj *list)
{
  int len = 0;
  for (; list->type == TCELL; list = list->cdr)
    len++;
  return list == Nil ? len : -1;
}

//======================================================================
// Evaluator
//======================================================================

static Obj *eval (void *root, Obj **env, Obj **obj);

static void
add_variable (void *root, Obj **env, Obj **sym, Obj **val)
{
  DEFINE2 (vars, tmp);
  *vars = (*env)->vars;
  *tmp = acons (root, sym, val, vars);
  (*env)->vars = *tmp;
}

// Returns a newly created environment frame.
static Obj *
push_env (void *root, Obj **env, Obj **vars, Obj **vals)
{
  DEFINE3 (map, sym, val);
  *map = Nil;
  for (; (*vars)->type == TCELL; *vars = (*vars)->cdr, *vals = (*vals)->cdr)
    {
      if ((*vals)->type != TCELL)
        ERROR ("Cannot apply function: number of argument does not match");
      *sym = (*vars)->car;
      *val = (*vals)->car;
      *map = acons (root, sym, val, map);
    }
  if (*vars != Nil)
    *map = acons (root, vars, vals, map);
  return make_env (root, map, env);
}                               /* end push_env */

// Evaluates the list elements from head and returns the last return value.
static Obj *
progn (void *root, Obj **env, Obj **list)
{
  DEFINE2 (lp, r);
  for (*lp = *list; *lp != Nil; *lp = (*lp)->cdr)
    {
      *r = (*lp)->car;
      *r = eval (root, env, r);
    }
  return *r;
}

// Evaluates all the list elements and returns their return values as a new list.
static Obj *
eval_list (void *root, Obj **env, Obj **list)
{
  DEFINE4 (head, lp, expr, result);
  *head = Nil;
  for (lp = list; *lp != Nil; *lp = (*lp)->cdr)
    {
      *expr = (*lp)->car;
      *result = eval (root, env, expr);
      *head = cons (root, result, head);
    }
  return reverse (*head);
}

static bool
is_list (Obj *obj)
{
  return obj == Nil || obj->type == TCELL;
}

static Obj *
apply_func (void *root, Obj **env __attribute__((unused)), Obj **fn, Obj **args)
{
  DEFINE3 (params, newenv, body);
  *params = (*fn)->params;
  *newenv = (*fn)->env;
  *newenv = push_env (root, newenv, params, args);
  *body = (*fn)->body;
  return progn (root, newenv, body);
}

// Apply fn with args.
static Obj *
apply (void *root, Obj **env, Obj **fn, Obj **args)
{
  if (!is_list (*args))
    ERROR ("argument must be a list");
  if ((*fn)->type == TPRIMITIVE)
    return (*fn)->fn (root, env, args);
  if ((*fn)->type == TFUNCTION)
    {
      DEFINE1 (eargs);
      *eargs = eval_list (root, env, args);
      return apply_func (root, env, fn, eargs);
    }
  ERROR ("unsupported apply");
}

// Searches for a variable by symbol. Returns null if not found.
static Obj *
find (Obj **env, Obj *sym)
{
  for (Obj *p = *env; p != Nil; p = p->up)
    {
      for (Obj *cell = p->vars; cell != Nil; cell = cell->cdr)
        {
          Obj *bind = cell->car;
          if (sym == bind->car)
            return bind;
        }
    }
  return NULL;
}

// Expands the given macro application form.
static Obj *
macroexpand (void *root, Obj **env, Obj **obj)
{
  if ((*obj)->type != TCELL || (*obj)->car->type != TSYMBOL)
    return *obj;
  DEFINE3 (bind, macro, args);
  *bind = find (env, (*obj)->car);
  if (!*bind || (*bind)->cdr->type != TMACRO)
    return *obj;
  *macro = (*bind)->cdr;
  *args = (*obj)->cdr;
  return apply_func (root, env, macro, args);
}

// Evaluates the S expression.
static Obj *
eval (void *root, Obj **env, Obj **obj)
{
  switch ((*obj)->type)
    {
    case TINT:
    case TPRIMITIVE:
    case TFUNCTION:
    case TTRUE:
    case TNIL:
    case TSTRING:
    case TVECTOR:
      // Self-evaluating objects
      return *obj;
    case TSYMBOL:
      {
        // Variable
        Obj *bind = find (env, *obj);
        if (!bind)
          ERROR ("Undefined symbol: %s", symbol_names[(*obj)->sy.sym_num]);
        return bind->cdr;
      }
    case TCELL:
      {
        // Function application form
        DEFINE3 (fn, expanded, args);
        *expanded = macroexpand (root, env, obj);
        if (*expanded != *obj)
          return eval (root, env, expanded);
        *fn = (*obj)->car;
        *fn = eval (root, env, fn);
        *args = (*obj)->cdr;
        if ((*fn)->type != TPRIMITIVE && (*fn)->type != TFUNCTION)
          ERROR ("The head of a list must be a function");
        return apply (root, env, fn, args);
      }
    default:
      ERROR ("Bug: eval: Unknown tag type: %d", (*obj)->type);
    }
}

//======================================================================
// Primitive functions and special forms
//======================================================================

// 'expr
static Obj *
prim_quote (void *root __attribute__((unused)),
            Obj **env __attribute__((unused)), Obj **list)
{
  if (length (*list) != 1)
    ERROR ("Malformed quote");
  return (*list)->car;
}

// (cons expr expr)
static Obj *
prim_cons (void *root, Obj **env, Obj **list)
{
  if (length (*list) != 2)
    ERROR ("Malformed cons");
  Obj *cell = eval_list (root, env, list);
  cell->cdr = cell->cdr->car;
  return cell;
}

static Obj *
prim_length (void *root, Obj **env, Obj **list)
{
  if (length (*list) != 2)
    ERROR ("Malformed length");
  Obj *cell = eval_list (root, env, list);
  switch (cell->car->type)
    {
    case TSTRING:
      return make_int (root, strlen (cell->car->str.str_bytes));
    case TCELL:
      return make_int (root, length (cell->car));
    case TVECTOR:
      return make_int (root, cell->car->vec.vec_size);
    default:
      return Nil;
    }
}                               /* end prim_length */

// (load <string-path>)
static Obj *
prim_load (void *root, Obj **env, Obj **list)
{
  DEFINE2 (val, res);
  Obj *args = eval_list (root, env, list);
  if (args->car->type != TSTRING)
    {
      if (debug_gc)
        {
          fprintf (stderr, ";load has bad argument \"");
          rps_print_encoded_string (stderr, args->car->str.str_bytes);
          fprintf (stderr, "\"\n");
          fflush (stderr);
        }
      return Nil;
    }
  if (args->cdr != Nil)
    {
      ERROR ("Malformed load");
    }
  char *path = strdup (args->car->str.str_bytes);
  bool ispipe = path[0] == '|' || path[0] == '!';
  FILE *ldfil = NULL;
  if (ispipe)
    ldfil = popen (path + 1, "r");
  else
    ldfil = fopen (path, "r");
  if (!ldfil)
    {
      if (debug_gc)
        {
          fprintf (stderr, ";load failure ");
          rps_print_encoded_string (stderr, path);
          fputc ('\n', stderr);
        }
      return Nil;
    };
  int count = 0;
  do
    {
      *val = read_expr (root, ldfil);
      *res = eval (root, env, val);
      count++;
      if (debug_gc)
        {
          fprintf (stderr, ";;load %s #%d -> ", path, count);
          print (*res, stderr);
          fputc ('\n', stderr);
          fflush (stderr);
        };
    }
  while (!feof (ldfil));
  fflush (NULL);
  if (ispipe)
    pclose (ldfil);
  else
    fclose (ldfil);
  return *res;
}                               /* end prim_load */

// (car <cell>)
static Obj *
prim_car (void *root, Obj **env, Obj **list)
{
  Obj *args = eval_list (root, env, list);
  if (args->car->type != TCELL || args->cdr != Nil)
    ERROR ("Malformed car");
  return args->car->car;
}

// (car <cell>)
static Obj *
prim_type (void *root, Obj **env, Obj **list)
{
  Obj *args = eval_list (root, env, list);
  return TypeSymb_Table[args->car->type];
}

// (cdr <cell>)
static Obj *
prim_cdr (void *root, Obj **env, Obj **list)
{
  Obj *args = eval_list (root, env, list);
  if (args->car->type != TCELL || args->cdr != Nil)
    ERROR ("Malformed cdr");
  return args->car->cdr;
}

// (eval ....)
static Obj *
prim_eval (void *root, Obj **env, Obj **list)
{
  DEFINE2 (expr, res);
  *expr = eval_list (root, env, list);
  *res = eval_list (root, env, expr);
  return *res;
}                               /* end prim_eval */

// (setq <symbol> expr)
static Obj *
prim_setq (void *root, Obj **env, Obj **list)
{
  if (length (*list) != 2 || (*list)->car->type != TSYMBOL)
    ERROR ("Malformed setq");
  DEFINE2 (bind, value);
  *bind = find (env, (*list)->car);
  if (!*bind)
    ERROR ("Unbound variable %s", symbol_names[(*list)->car->sy.sym_num]);
  *value = (*list)->cdr->car;
  *value = eval (root, env, value);
  (*bind)->cdr = *value;
  return *value;
}

// (setcar <cell> expr)
static Obj *
prim_setcar (void *root, Obj **env, Obj **list)
{
  DEFINE1 (args);
  *args = eval_list (root, env, list);
  if (length (*args) != 2 || (*args)->car->type != TCELL)
    ERROR ("Malformed setcar");
  (*args)->car->car = (*args)->cdr->car;
  return (*args)->car;
}

// (while cond expr ...)
static Obj *
prim_while (void *root, Obj **env, Obj **list)
{
  if (length (*list) < 2)
    ERROR ("Malformed while");
  DEFINE2 (cond, exprs);
  *cond = (*list)->car;
  while (eval (root, env, cond) != Nil)
    {
      *exprs = (*list)->cdr;
      eval_list (root, env, exprs);
    }
  return Nil;
}

// (gensym)
static Obj *
prim_gensym (void *root, Obj **env __attribute__((unused)),
             Obj **list __attribute__((unused)))
{
  static int count = 0;
  char buf[32];
  memset (buf, 0, sizeof (buf));
  snprintf (buf, sizeof (buf), "G__%d", count++);
  return make_symbol (root, buf);
}

// (+ <integer> ...)
static Obj *
prim_plus (void *root, Obj **env, Obj **list)
{
  int sum = 0;
  for (Obj *args = eval_list (root, env, list); args != Nil; args = args->cdr)
    {
      if (args->car->type != TINT)
        ERROR ("+ takes only numbers");
      sum += args->car->value;
    }
  return make_int (root, sum);
}

// (- <integer> ...)
static Obj *
prim_minus (void *root, Obj **env, Obj **list)
{
  Obj *args = eval_list (root, env, list);
  for (Obj *p = args; p != Nil; p = p->cdr)
    if (p->car->type != TINT)
      ERROR ("- takes only numbers");
  if (args->cdr == Nil)
    return make_int (root, -args->car->value);
  int r = args->car->value;
  for (Obj *p = args->cdr; p != Nil; p = p->cdr)
    r -= p->car->value;
  return make_int (root, r);
}

// (* <integer> ...)
static Obj *
prim_mult (void *root, Obj **env, Obj **list)
{
  int prod = 1;
  for (Obj *args = eval_list (root, env, list); args != Nil; args = args->cdr)
    {
      if (args->car->type != TINT)
        ERROR ("* takes only numbers");
      prod *= args->car->value;
    }
  return make_int (root, prod);
}

// (/ <integer> ...)
static Obj *
prim_div (void *root, Obj **env, Obj **list)
{
  int quo = 1;
  for (Obj *args = eval_list (root, env, list); args != Nil; args = args->cdr)
    {
      if (args->car->type != TINT)
        ERROR ("* takes only numbers");
      if (args->car->value == 0)
        return Nil;
      quo /= args->car->value;
    }
  return make_int (root, quo);
}

// (% <integer> ...)
static Obj *
prim_mod (void *root, Obj **env, Obj **list)
{
  int mod = 0;
  int ix = 0;
  for (Obj *args = eval_list (root, env, list); args != Nil; args = args->cdr)
    {
      if (args->car->type != TINT)
        ERROR ("%% takes only numbers");
      if (args->car->value == 0)
        return Nil;
      else if (ix == 0)
        mod = args->car->value;
      else
        mod %= args->car->value;
      ix++;
    }
  return make_int (root, mod);
}

// (< <integer> <integer>) or (< <string> <string>) or (< <symbol> <symbol>)
static Obj *
prim_lt (void *root, Obj **env, Obj **list)
{
  Obj *args = eval_list (root, env, list);
  if (length (args) != 2)
    ERROR ("malformed <");
  Obj *x = args->car;
  Obj *y = args->cdr->car;
  if (x == y)
    return Nil;
  if (x->type != y->type)
    {
      if (debug_gc)
        WARNING ("< needs two arguments (of same type)");
      return Nil;
    };
  switch (x->type)
    {
    case TINT:
      return x->value < y->value ? True : Nil;
    case TSTRING:
      return (strcmp (x->str.str_bytes, y->str.str_bytes) < 0) ? True : Nil;
    case TSYMBOL:
      {
        const char *xname = symbol_names[x->sy.sym_num];
        const char *yname = symbol_names[y->sy.sym_num];
        assert (xname);
        assert (yname);
        return (strcmp (xname, yname) < 0) ? True : Nil;
      }
    case TTRUE:
    case TNIL:
      return Nil;
    default:
      if (debug_gc)
        WARNING ("< need two arguments of scalar type");
      return Nil;
    }
}                               /* end prim_lt */

// (<= <integer> <integer>) or (<= <string> <string>) or (<= <symbol> <symbol>)
static Obj *
prim_le (void *root, Obj **env, Obj **list)
{
  Obj *args = eval_list (root, env, list);
  if (length (args) != 2)
    ERROR ("malformed <=");
  Obj *x = args->car;
  Obj *y = args->cdr->car;
  if (x == y)
    return True;
  if (x->type != y->type)
    {
      if (debug_gc)
        WARNING ("<= needs two arguments (of same type)");
      return Nil;
    };
  switch (x->type)
    {
    case TINT:
      return x->value <= y->value ? True : Nil;
    case TSTRING:
      return (strcmp (x->str.str_bytes, y->str.str_bytes) <= 0) ? True : Nil;
    case TSYMBOL:
      {
        const char *xname = symbol_names[x->sy.sym_num];
        const char *yname = symbol_names[y->sy.sym_num];
        assert (xname);
        assert (yname);
        return (strcmp (xname, yname) <= 0) ? True : Nil;
      }
    case TTRUE:
    case TNIL:
      return True;
    default:
      if (debug_gc)
        WARNING ("< need two arguments of scalar type");
      return Nil;
    }
}                               /* end prim_le */

// (> <integer> <integer>)
static Obj *
prim_gt (void *root, Obj **env, Obj **list)
{
  Obj *args = eval_list (root, env, list);
  if (length (args) != 2)
    ERROR ("malformed >");
  Obj *x = args->car;
  Obj *y = args->cdr->car;
  if (x == y)
    return Nil;
  if (x->type != y->type)
    {
      if (debug_gc)
        WARNING ("> needs two arguments (of same type)");
      return Nil;
    };
  switch (x->type)
    {
    case TINT:
      return x->value <= y->value ? True : Nil;
    case TSTRING:
      return (strcmp (x->str.str_bytes, y->str.str_bytes) > 0) ? True : Nil;
    case TSYMBOL:
      {
        const char *xname = symbol_names[x->sy.sym_num];
        const char *yname = symbol_names[y->sy.sym_num];
        assert (xname);
        assert (yname);
        return (strcmp (xname, yname) > 0) ? True : Nil;
      }
    case TTRUE:
    case TNIL:
      return Nil;
    default:
      if (debug_gc)
        WARNING ("< need two arguments of scalar type");
      return Nil;
    }
}                               /* end prim_gt */

// (>= <integer> <integer>) or (>= <string> <string>) or (>= <symbol> <symbol>)
static Obj *
prim_ge (void *root, Obj **env, Obj **list)
{
  Obj *args = eval_list (root, env, list);
  if (length (args) != 2)
    ERROR ("malformed <=");
  Obj *x = args->car;
  Obj *y = args->cdr->car;
  if (x == y)
    return True;
  if (x->type != y->type)
    {
      if (debug_gc)
        WARNING (">= needs two arguments (of same type)");
      return Nil;
    };
  switch (x->type)
    {
    case TINT:
      return x->value <= y->value ? True : Nil;
    case TSTRING:
      return (strcmp (x->str.str_bytes, y->str.str_bytes) >= 0) ? True : Nil;
    case TSYMBOL:
      {
        const char *xname = symbol_names[x->sy.sym_num];
        const char *yname = symbol_names[y->sy.sym_num];
        assert (xname);
        assert (yname);
        return (strcmp (xname, yname) >= 0) ? True : Nil;
      }
    case TTRUE:
    case TNIL:
      return Nil;
    default:
      if (debug_gc)
        WARNING (">= need two arguments of scalar type");
      return Nil;
    }
}                               /* end prim_ge */


static Obj *
handle_function (void *root, Obj **env, Obj **list, int type)
{
  if ((*list)->type != TCELL || !is_list ((*list)->car)
      || (*list)->cdr->type != TCELL)
    ERROR ("Malformed lambda");
  Obj *p = (*list)->car;
  for (; p->type == TCELL; p = p->cdr)
    if (p->car->type != TSYMBOL)
      ERROR ("Parameter must be a symbol");
  if (p != Nil && p->type != TSYMBOL)
    ERROR ("Parameter must be a symbol");
  DEFINE2 (params, body);
  *params = (*list)->car;
  *body = (*list)->cdr;
  return make_function (root, env, type, params, body);
}

// (lambda (<symbol> ...) expr ...)
static Obj *
prim_lambda (void *root, Obj **env, Obj **list)
{
  return handle_function (root, env, list, TFUNCTION);
}

static Obj *
handle_defun (void *root, Obj **env, Obj **list, int type)
{
  if ((*list)->car->type != TSYMBOL || (*list)->cdr->type != TCELL)
    ERROR ("Malformed defun");
  DEFINE3 (fn, sym, rest);
  *sym = (*list)->car;
  *rest = (*list)->cdr;
  *fn = handle_function (root, env, rest, type);
  add_variable (root, env, sym, fn);
  return *fn;
}

// (defun <symbol> (<symbol> ...) expr ...)
static Obj *
prim_defun (void *root, Obj **env, Obj **list)
{
  return handle_defun (root, env, list, TFUNCTION);
}

// (define <symbol> expr)
static Obj *
prim_define (void *root, Obj **env, Obj **list)
{
  if (length (*list) != 2 || (*list)->car->type != TSYMBOL)
    ERROR ("Malformed define");
  DEFINE2 (sym, value);
  *sym = (*list)->car;
  *value = (*list)->cdr->car;
  *value = eval (root, env, value);
  add_variable (root, env, sym, value);
  return *value;
}

// (defmacro <symbol> (<symbol> ...) expr ...)
static Obj *
prim_defmacro (void *root, Obj **env, Obj **list)
{
  return handle_defun (root, env, list, TMACRO);
}

// (macroexpand expr)
static Obj *
prim_macroexpand (void *root, Obj **env, Obj **list)
{
  if (length (*list) != 1)
    ERROR ("Malformed macroexpand");
  DEFINE1 (body);
  *body = (*list)->car;
  return macroexpand (root, env, body);
}

// (vector expr ...)
static Obj *
prim_vector (void *root, Obj **env, Obj **list)
{
  int ln = -1;
  DEFINE3 (lp, res, elem);
  *lp = eval_list (root, env, list);
  ln = length (*lp);
  *res = alloc (root, TVECTOR, sizeof (Obj) + ln * sizeof (Obj *));
  (*res)->vec.vec_size = ln;
  for (int ix = 0; ix < ln; ix++)
    {
      (*res)->vec.vec_data[ix] = *elem = (*lp)->car;
      *lp = (*lp)->cdr;
    };
  return *res;
}                               /* end prim_vector */


// (vector-get vector-expr rank-expr)
static Obj *
prim_vector_get (void *root, Obj **env, Obj **list)
{
  DEFINE3 (lp, vec, rank);
  *lp = eval_list (root, env, list);
  if (length (*lp) != 2)
    ERROR ("vector-get needs two arguments");
  *vec = (*list)->car;
  *rank = (*list)->cdr->car;
  if (!*vec || (*vec)->type != TVECTOR)
    {
      if (debug_gc)
        WARNING ("first arg of vector-get is not a vector");
      return Nil;
    };
  if (!*rank || (*rank)->type != TINT)
    {
      if (debug_gc)
        WARNING ("second arg of vector-get is not an int");
      return Nil;
    };
  intptr_t intrank = (*rank)->value;
  uint32_t vecsiz = (*vec)->vec.vec_size;
  if (intrank < 0)
    intrank += (intptr_t) vecsiz;
  if (intrank >= 0 && intrank < (intptr_t) vecsiz)
    return (*vec)->vec.vec_data[intrank];
  return Nil;
}                               /* end prim_vector_get */


// (vector-put vector-expr rank-expr value-expr)
static Obj *
prim_vector_put (void *root, Obj **env, Obj **list)
{
  DEFINE4 (lp, vec, rank, elem);
  *lp = eval_list (root, env, list);
  if (length (*lp) != 3)
    ERROR ("vector-put needs three arguments");
  *vec = (*list)->car;
  *rank = (*list)->cdr->car;
  *elem = (*list)->cdr->cdr->car;
  if (!*vec || (*vec)->type != TVECTOR)
    {
      if (debug_gc)
        WARNING ("first arg of vector-put is not a vector");
      return Nil;
    };
  if (!*rank || (*rank)->type != TINT)
    {
      if (debug_gc)
        WARNING ("second arg of vector-put is not an int");
      return Nil;
    };
  intptr_t intrank = (*rank)->value;
  uint32_t vecsiz = (*vec)->vec.vec_size;
  if (intrank < 0)
    intrank += (intptr_t) vecsiz;
  if (intrank >= 0 && intrank < (intptr_t) vecsiz)
    (*vec)->vec.vec_data[intrank] = *elem;
  return True;
}                               /* end prim_vector_put */


// (list expr ...)
static Obj *
prim_list (void *root, Obj **env, Obj **list)
{
  return eval_list (root, env, list);
}                               /* end prim_list */

// (println expr)
static Obj *
prim_println (void *root, Obj **env, Obj **list)
{
  DEFINE1 (tmp);
  *tmp = (*list)->car;
  print (eval (root, env, tmp), stdout);
  printf ("\n");
  fflush (stdout);
  return Nil;
}

// (if expr expr expr ...)
static Obj *
prim_if (void *root, Obj **env, Obj **list)
{
  if (length (*list) < 2)
    ERROR ("Malformed if");
  DEFINE3 (cond, then, els);
  *cond = (*list)->car;
  *cond = eval (root, env, cond);
  if (*cond != Nil)
    {
      *then = (*list)->cdr->car;
      return eval (root, env, then);
    }
  *els = (*list)->cdr->cdr;
  return *els == Nil ? Nil : progn (root, env, els);
}

// (= <integer> <integer>)
static Obj *
prim_num_eq (void *root, Obj **env, Obj **list)
{
  if (length (*list) != 2)
    ERROR ("Malformed =");
  Obj *values = eval_list (root, env, list);
  Obj *x = values->car;
  Obj *y = values->cdr->car;
  if (x->type != TINT || y->type != TINT)
    ERROR ("= only takes numbers");
  return x->value == y->value ? True : Nil;
}

// (eq expr expr)
static Obj *
prim_eq (void *root, Obj **env, Obj **list)
{
  if (length (*list) != 2)
    ERROR ("Malformed eq");
  Obj *values = eval_list (root, env, list);
  return values->car == values->cdr->car ? True : Nil;
}

static void
add_primitive (void *root, Obj **env, char *name, Primitive *fn)
{
  DEFINE2 (sym, prim);
  *sym = intern (root, name);
  *prim = make_primitive (root, fn);
  add_variable (root, env, sym, prim);
}

static void
define_constants (void *root, Obj **env)
{
  DEFINE2 (sym, val);
  *sym = intern (root, "t");
  add_variable (root, env, sym, &True);
#define ADD_TYPE_CONSTANT(TyNum,Name) do {      \
    *sym = intern(root,Name);                   \
    TypeSymb_Table[TyNum] = *sym; } while(0)
  ADD_TYPE_CONSTANT (TINT, "int");
  ADD_TYPE_CONSTANT (TCELL, "cell");
  ADD_TYPE_CONSTANT (TSTRING, "string");
  ADD_TYPE_CONSTANT (TSYMBOL, "symbol");
  ADD_TYPE_CONSTANT (TPRIMITIVE, "primitive");
  ADD_TYPE_CONSTANT (TFUNCTION, "function");
  ADD_TYPE_CONSTANT (TMACRO, "macro");
  ADD_TYPE_CONSTANT (TENV, "env");
  ADD_TYPE_CONSTANT (TVECTOR, "vector");
#undef ADD_TYPE_CONSTANT
  *sym = intern(root, "my-git");
  *val = make_string(root, SHORT_GIT);
  add_variable (root, env, sym, val);
}

static void
define_primitives (void *root, Obj **env)
{
  add_primitive (root, env, "quote", prim_quote);
  add_primitive (root, env, "cons", prim_cons);
  add_primitive (root, env, "car", prim_car);
  add_primitive (root, env, "cdr", prim_cdr);
  add_primitive (root, env, "type", prim_type);
  add_primitive (root, env, "setq", prim_setq);
  add_primitive (root, env, "setcar", prim_setcar);
  add_primitive (root, env, "while", prim_while);
  add_primitive (root, env, "gensym", prim_gensym);
  add_primitive (root, env, "+", prim_plus);
  add_primitive (root, env, "-", prim_minus);
  add_primitive (root, env, "*", prim_mult);
  add_primitive (root, env, "/", prim_div);
  add_primitive (root, env, "%", prim_mod);
  add_primitive (root, env, "<", prim_lt);
  add_primitive (root, env, "<=", prim_le);
  add_primitive (root, env, ">", prim_gt);
  add_primitive (root, env, ">=", prim_ge);
  add_primitive (root, env, "define", prim_define);
  add_primitive (root, env, "defun", prim_defun);
  add_primitive (root, env, "defmacro", prim_defmacro);
  add_primitive (root, env, "macroexpand", prim_macroexpand);
  add_primitive (root, env, "lambda", prim_lambda);
  add_primitive (root, env, "if", prim_if);
  add_primitive (root, env, "load", prim_load);
  add_primitive (root, env, "eval", prim_eval);
  add_primitive (root, env, "=", prim_num_eq);
  add_primitive (root, env, "eq", prim_eq);
  add_primitive (root, env, "println", prim_println);
  add_primitive (root, env, "list", prim_list);
  add_primitive (root, env, "vector", prim_vector);
  // prim_length should work for strings, lists, vectors
  add_primitive (root, env, "length", prim_length);
  add_primitive (root, env, "vector-get", prim_vector_get);
  add_primitive (root, env, "vector-put", prim_vector_put);
}                               /* end define_primitives */

//======================================================================
// Entry point
//======================================================================

// Returns true if the environment variable is defined and not the empty string.
static bool
getEnvFlag (char *name)
{
  char *val = getenv (name);
  return val && val[0];
}

void
initialize_symbols (void)
{
  const size_t inilen = 32;
  symbol_names = calloc (inilen, sizeof (char *));
  if (!symbol_names)
    ERROR ("failed to allocate %zd elements for symbol_names: %s\n",
           inilen, strerror (errno));
  nb_symbols = 0;
  length_symbols = (uint32_t) inilen;
  if (debug_gc)
    printf ("allocated symbols table for %d names\n", (int) length_symbols);
}                               /* end initialize_symbols */

static int prog_argc;
static char **prog_argv;

const char *
prog_getarg (int rank)
{
  if (rank < 0)
    rank += prog_argc;
  if (rank >= 0 && rank < prog_argc)
    return prog_argv[rank];
  return NULL;
}

int
prog_argcount (void)
{
  return prog_argc;
}

int
main (int argc, char **argv)
{
  prog_argc = argc;
  prog_argv = argv;
  // Debug flags
  debug_gc = getEnvFlag ("MINILISP_DEBUG_GC");
  always_gc = getEnvFlag ("MINILISP_ALWAYS_GC");
  if (argc > 1 && !strcmp (argv[1], "--version"))
    {
      printf ("%s git %s: (minilisp improved by Basile Starynkevitch)\n",
              argv[0], short_git);
      printf ("\t see bstarynk/minilisp on github.com\n");
      printf ("\t using GNU libc %s\n", gnu_get_libc_version ());
      exit (0);
    }
  else if (argc > 1 && !strcmp (argv[1], "--help"))
    {
      printf ("%s usage (minilisp improved by Basile Starynkevitch)\n", argv[0]);
      printf ("\t --help              # this help\n");
      printf ("\t --version           # version information\n");
      printf ("\t --debug             # debug flag\n");
      printf ("\t                     # or $MINILISP_DEBUG_GC\n");
      printf ("\t --always            # always run the garbage collector\n");
      printf ("\t                     # or $MINILISP_ALWAYS_GC\n");
      exit (0);
    }
  rps_main_thread_handle = pthread_self ();
  pthread_setname_np (rps_main_thread_handle, "mainth");
  rps_backtrace_common_state =
    backtrace_create_state (argv[0], (int) true, rps_backtrace_error_cb, NULL);
  if (!rps_backtrace_common_state)
    {
      fprintf (stderr, "%s failed to make backtrace state.\n", argv[0]);
      exit (EXIT_FAILURE);
    };
  /// first argument scan for --debug and --always
  for (int aix = 1; aix < argc; aix++)
    {
      const char *curarg = argv[aix];
      if (!strcmp (curarg, "--debug"))
        debug_gc = true;
      else if (!strcmp (curarg, "--always"))
        always_gc = true;
    }
  // Memory allocation
  memory = alloc_semispace ();
  initialize_symbols ();
  if (debug_gc)
    {
      printf ("%s enables debugging (git %s)\n", argv[0], short_git);
      printf ("\t sizeof(Obj)=%zd alignof(Obj)=%zd\n", sizeof (Obj), alignof (Obj));
      printf ("\t main at %p\n", &main);
    }
  if (always_gc)
    printf ("%s with always run the garbage collector (git %s)\n",
            argv[0], short_git);
  fflush (NULL);
  // Constants and primitives
  void *root = NULL;
  DEFINE4 (env, expr, argval, res);
  *env = make_env (root, &Nil, &Nil);
  define_constants (root, env);
  define_primitives (root, env);
  /// second argument scan for --load <file> and --eval <string>
  for (int aix = 1; aix < argc - 1; aix++)
    {
      const char *curarg = argv[aix];
      const char *nextarg = argv[aix + 1];
      *argval = make_string (root, nextarg);
      if (!strcmp (curarg, "--load"))
        {
          if (debug_gc)
            printf (";loading %s\n", nextarg);
          fflush (NULL);
          *res = prim_load (*argval, env, root);
          if (debug_gc)
            {
              printf (";loaded %s ->", nextarg);
              print (*res, stdout);
              putc ('\n', stdout);
            };
          fflush (NULL);
        }
      else if (!strcmp (curarg, "--eval"))
        {
          if (debug_gc)
            printf (";evaling %s\n", nextarg);
          fflush (NULL);
          *res = eval (*argval, env, root);
          if (debug_gc)
            {
              printf (";evaled %s ->", nextarg);
              print (*res, stdout);
              putc ('\n', stdout);
            };
          fflush (NULL);
        }
    }

  // The main loop
  for (;;)
    {
      *expr = read_expr (root, stdin);
      if (!*expr)
        return 0;
      if (*expr == Cparen)
        ERROR ("Stray close parenthesis");
      if (*expr == Dot)
        ERROR ("Stray dot");
      print (eval (root, env, expr), stdout);
      printf ("\n");
      fflush (NULL);
    }
  return 0;
}                               /* end main */
