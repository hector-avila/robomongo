/*
 * dino-robomongo Linux fix.
 *
 * The legacy robomongo-shell (MongoDB 4.2 fork) objects reference the
 * glibc-internal resolver names __res_nsearch and __dn_expand, because the
 * glibc the shell was built against renamed the public resolv.h API to
 * those internal names.
 *
 * Since glibc 2.34 the public res_nsearch/dn_expand implementations live in
 * libc under the default GLIBC_2.34 version, while the old __-prefixed
 * names only remain as non-default compat symbols. The linker refuses to
 * satisfy the unversioned references from the shell objects with those
 * non-default compat definitions, so the application fails to link.
 *
 * This shim forwards the legacy internal names to the public API.
 */

extern int res_nsearch(void *state,
                       const char *dname,
                       int class_,
                       int type,
                       unsigned char *answer,
                       int anslen);

extern int dn_expand(const unsigned char *msg,
                     const unsigned char *eomorig,
                     const unsigned char *comp_dn,
                     char *exp_dn,
                     int length);

int __res_nsearch(void *state,
                  const char *dname,
                  int class_,
                  int type,
                  unsigned char *answer,
                  int anslen)
{
    return res_nsearch(state, dname, class_, type, answer, anslen);
}

int __dn_expand(const unsigned char *msg,
                const unsigned char *eomorig,
                const unsigned char *comp_dn,
                char *exp_dn,
                int length)
{
    return dn_expand(msg, eomorig, comp_dn, exp_dn, length);
}
