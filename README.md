# threads.h for macOS

macOS doesn't support the C11 header `threads.h` and doesn't have library
support for C11 threads. The `threads.h` and `threads.c` files provide this
missing support.

Specifically, the functions and data types declared in `threads.h` are intended to match the behavior described in [POSIX.1-2024][threads_h]. Any mismatch in behavior is a bug in this implementation. Please report it by filing an issue.

By design, most of `threads.h` functionality can be implemented as a minimal wrapper over pthreads. There are three places where the implementation is more than a minimal wrapper.

1. The functions `call_once`, `cnd_destroy`, `mtx_destroy`, and `tss_delete`
   lack the ability to return an error. If the corresponding `pthread`
   functions `pthread_once`, `pthread_cond_destroy`, `pthread_mutex_destroy`,
   and `pthread_key_destroy` return an error, these four functions will abort.

2. `mtx_timedlock` cannot be implemented using `pthread_mutex_timedlock`
   because macOS doesn't support `pthread_mutex_timedlock`. Instead,
   `mtx_timedlock` is implemented by using by using a second mutex and a
   condition variable. This is how macOS implements `NSLock`'s
   [`lockBeforeDate:`](https://developer.apple.com/documentation/foundation/nslock/lock(before:)?language=objc)
   method. (As far as I know, this implementation detail is not documented.)

3. `thrd_create` requires a function pointer of type `int (*)(void *)` which
   it will call on the new thread. In contrast, `pthread_create` requires a
   function pointer of type `void *(*)(void *)`.

   According to the C standard, these are not compatible function types and it
   is undefined behavior to call a function through a pointer of an
   incompatible type. Therefore, we cannot simply cast the thread start
   function pointer to the type expected by `pthread_create`.
   
   If the argument to the thread start function is `NULL`, then this
   implementation uses a lightweight trampoline function on the newly created
   thread to call the user's thread start function. If the argument is **not**
   `NULL`, then memory is allocated to hold `{thread_start_function,
   argument}`. This is passed as the argument to the trampoline which will
   extract the thread start function and real argument, free the trampoline
   function's argument, and then call the user's thread start function with
   the user's argument.

## Should I use this?

Probably not. Quoting from [POSIX][threads_h],

> The features provided by [`<threads.h>`][threads_h] are not as extensive as
> those provided by [`<pthread.h>`][pthread_h]. It is present on POSIX.1
> implementations in order to facilitate porting of ISO C programs that use
> it. It is recommended that applications intended for use on POSIX.1
> implementations use `<pthread.h>` rather than `<threads.h>` even if none of
> the additional features are needed initially, to save the need to convert
> should the need to use them arise later in the application's lifecycle.

## Tests

There are a few tests in the `tests` directory which you can run by running
`make` in that directory.

[threads_h]: https://pubs.opengroup.org/onlinepubs/9799919799/basedefs/threads.h.html
[pthread_h]: https://pubs.opengroup.org/onlinepubs/9799919799/basedefs/pthread.h.html
