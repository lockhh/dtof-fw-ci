#ifndef TEST_FRAMEWORK_H
#define TEST_FRAMEWORK_H

/*
 * 主机测试框架（C99 / gcc 4.7 可用，零第三方依赖）
 * =================================================
 * 用法：
 *      #define TF_MODULE "crc32"       // 必填：case id 前缀
 *      #include "test_framework.h"
 *
 *      TEST_CASE(null_input)
 *      {
 *          CHECK(ptr == NULL);
 *          CHECK_EQ(rc, 0);
 *      }
 *
 * 一个 .c 编译成一个 exe，exe 里可以放任意多个 TEST_CASE。
 * 运行结果按 JSON Lines 打到 stdout，一行一个 case：
 *
 *   {"case":"crc32::null_input","status":"pass","message":"","file":"...","line":0}
 *   {"case":"crc32::x","status":"fail","message":"CHECK failed: ...","file":"...","line":12}
 *
 * 约定：
 *   - 一个 case 内任何 CHECK 失败都会立刻打一行 fail（带文件/行号），
 *     但**不 abort**，剩余 CHECK 和剩余 case 继续跑；
 *   - 一个 case 全部 CHECK 通过，则在 case 结束时打一行 pass（line=0）；
 *   - 因此同一个 case 可能有多行 fail（每个失败断言一行），
 *     run_host_tests.py 按 case 聚合：出现任意 fail 即整条 case 失败；
 *   - 进程始终返回 0。崩溃/超时由 Python 侧按 fail 处理。
 *
 * 注册机制：TEST_CASE 生成一个静态函数，并用 GCC 的
 * __attribute__((constructor)) 在 main 之前登记到固定数组。
 * （不用 ELF/PE 的 section 收集，MinGW 与 Linux 行为一致。）
 */

#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define TF_MAX_CASES 64

typedef void (*tf_test_fn)(void);

typedef struct {
    const char *name;
    tf_test_fn  fn;
    int         line;   /* 源码行号：构造函数执行顺序在不同 gcc 上不一致，
                           用行号在 main 里排序，保证按源码顺序跑 */
} tf_case_entry_t;

static tf_case_entry_t g_tf_cases[TF_MAX_CASES];
static int             g_tf_case_count = 0;

/* 模块名：优先用用例文件在 include 之前 #define 的 TF_MODULE */
#ifdef TF_MODULE
static const char     *g_tf_module = TF_MODULE;
#else
static const char     *g_tf_module = "case";
#endif
static const char     *g_tf_current = "";
static int             g_tf_failures = 0;

/* ---------- JSON 输出 ---------- */

static void tf_json_string(const char *s)
{
    putchar('"');
    if (s == NULL) {
        s = "";
    }
    while (*s != '\0') {
        unsigned char c = (unsigned char)*s++;
        switch (c) {
        case '"':  fputs("\\\"", stdout); break;
        case '\\': fputs("\\\\", stdout); break;
        case '\n': fputs("\\n", stdout);  break;
        case '\r': fputs("\\r", stdout);  break;
        case '\t': fputs("\\t", stdout);  break;
        default:
            if (c < 0x20U) {
                printf("\\u%04x", (unsigned int)c);
            } else {
                putchar((int)c);
            }
            break;
        }
    }
    putchar('"');
}

static void tf_emit(const char *status, const char *message, const char *file, int line)
{
    char id[192];

    /* 模块名与 case 名都是 C 标识符，拼接后不会超长 */
    sprintf(id, "%s::%s", g_tf_module, g_tf_current);

    fputs("{\"case\":", stdout);
    tf_json_string(id);
    fputs(",\"status\":", stdout);
    tf_json_string(status);
    fputs(",\"message\":", stdout);
    tf_json_string(message);
    fputs(",\"file\":", stdout);
    tf_json_string(file);
    printf(",\"line\":%d}\n", line);
    fflush(stdout);
}

/* ---------- 断言失败上报 ---------- */

static void tf_report_failure(const char *file, int line, const char *expr, const char *detail)
{
    char msg[512];

    if ((detail != NULL) && (detail[0] != '\0')) {
        sprintf(msg, "CHECK failed: %s (%s)", expr, detail);
    } else {
        sprintf(msg, "CHECK failed: %s", expr);
    }
    g_tf_failures++;
    tf_emit("fail", msg, file, line);
}

/* ---------- case 注册 ---------- */

static void tf_register(const char *name, tf_test_fn fn, int line)
{
    if (g_tf_case_count < TF_MAX_CASES) {
        g_tf_cases[g_tf_case_count].name = name;
        g_tf_cases[g_tf_case_count].fn = fn;
        g_tf_cases[g_tf_case_count].line = line;
        g_tf_case_count++;
    }
}

/*
 * TEST_MODULE("xxx")：设置本文件的 case id 前缀。
 * 推荐直接在 include 之前 #define TF_MODULE "xxx"；
 * TEST_MODULE 保留给需要显式设置（或条件设置）的场景。
 */
#define TEST_MODULE(m)                                                    \
    static void tf_module_setter(void) __attribute__((constructor));      \
    static void tf_module_setter(void) { g_tf_module = (m); }

/*
 * TEST_CASE(name)：定义 static void tf_case_<name>(void)，
 * 并在 main 之前把它登记进用例表。
 */
#define TEST_CASE(name)                                                   \
    static void tf_case_##name(void);                                     \
    static void tf_register_##name(void) __attribute__((constructor));    \
    static void tf_register_##name(void) {                                \
        tf_register(#name, tf_case_##name, __LINE__);                     \
    }                                                                     \
    static void tf_case_##name(void)

/* ---------- 断言宏 ---------- */

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            tf_report_failure(__FILE__, __LINE__, #cond, NULL);           \
        }                                                                 \
    } while (0)

/* 注意：参数只求值一次；按 unsigned long 比较，适用于 32 位整数/枚举 */
#define CHECK_EQ(actual, expected)                                        \
    do {                                                                  \
        unsigned long tf_a_ = (unsigned long)(actual);                    \
        unsigned long tf_b_ = (unsigned long)(expected);                  \
        if (tf_a_ != tf_b_) {                                             \
            char tf_d_[128];                                              \
            sprintf(tf_d_, "0x%lX != 0x%lX", tf_a_, tf_b_);               \
            tf_report_failure(__FILE__, __LINE__,                         \
                              #actual " == " #expected, tf_d_);           \
        }                                                                 \
    } while (0)

/* ---------- main ---------- */

int main(void)
{
    int i;
    int j;

    /* 按源码行号排序：gcc 4.7(MinGW) 的 constructor 执行顺序与声明顺序相反，
     * 排序后无论编译器怎么排，都按用例在文件里出现的顺序跑，输出可复现。 */
    for (i = 1; i < g_tf_case_count; i++) {
        tf_case_entry_t key = g_tf_cases[i];

        j = i - 1;
        while ((j >= 0) && (g_tf_cases[j].line > key.line)) {
            g_tf_cases[j + 1] = g_tf_cases[j];
            j--;
        }
        g_tf_cases[j + 1] = key;
    }

    for (i = 0; i < g_tf_case_count; i++) {
        g_tf_current = g_tf_cases[i].name;
        g_tf_failures = 0;
        g_tf_cases[i].fn();
        if (g_tf_failures == 0) {
            tf_emit("pass", "", "", 0);
        }
    }
    fflush(stdout);
    return 0;
}

#endif /* TEST_FRAMEWORK_H */
