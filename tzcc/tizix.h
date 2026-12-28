#ifndef TIZIX_H
#define TIZIX_H

/* path のアセンブリを in-place で Tizix 用 IY 相対 PIC へ変換する。成功 0 / 失敗 1。 */
int tizix_iy_transform(const char *path);

/* SM83(ゲームボーイ)版: 基準番地 = BC の位置独立コードへ変換する(tizix_sm83.c)。 */
extern int g_sm83_xip;                       /* --sm83-xip */
int tizix_sm83_pre(const char *path);        /* 第 1 段: jp -> jr(peep.py の前) */
int tizix_sm83_transform(const char *path);  /* 第 2 段: SM83 の命令へ展開(peep.py の後) */

#endif
