# 組み立てて作られる文のうち、よく出るもの（戦闘など）の型を作る → work/data/core_tmpl.json, core_words.json
# 型の穴 {0} {1} … には名前などが入り、表示のとき名詞句として訳される。
import json, os
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
T = {}      # 型
WORDS = {}  # 部品
def t(en, ja): T[en] = ja

# ---- 武器の攻撃（character::AddWeaponHitMessage） ----
# 英: [主語] [critically] strike/slash/stab(s) [相手] [in the 部位] [with his 武器]!
WV = [('strike', 'strikes', '打った'), ('slash', 'slashes', '斬った'), ('stab', 'stabs', '突いた')]
for v1, v3, vj in WV:
    for crit, cj in (('', ''), ('critically ', '会心の一撃で')):
        # あなたが攻撃
        t('You %s%s {0}!' % (crit, v1), 'あなたは%s{0}を%s！' % (cj, vj))
        t('You %s%s {0} in the {1}!' % (crit, v1), 'あなたは%s{0}の{1}を%s！' % (cj, vj))
        # あなたが攻撃される
        t('{0} %s%s you!' % (crit, v3), '{0}は%sあなたを%s！' % (cj, vj))
        t('{0} %s%s you in the {1}!' % (crit, v3), '{0}は%sあなたの{1}を%s！' % (cj, vj))
        t('{0} %s%s you with {1} {2}!' % (crit, v3), '{0}は{2}で%sあなたを%s！' % (cj, vj))
        t('{0} %s%s you in the {1} with {2} {3}!' % (crit, v3), '{0}は{3}で%sあなたの{1}を%s！' % (cj, vj))
        # ほかの者どうし
        t('{0} %s%s {1}!' % (crit, v3), '{0}は%s{1}を%s！' % (cj, vj))
        t('{0} %s%s {1} in the {2}!' % (crit, v3), '{0}は%s{1}の{2}を%s！' % (cj, vj))
        t('{0} %s%s {1} with {2} {3}!' % (crit, v3), '{0}は{3}で%s{1}を%s！' % (cj, vj))
        t('{0} %s%s {1} in the {2} with {3} {4}!' % (crit, v3), '{0}は{4}で%s{1}の{2}を%s！' % (cj, vj))

# ---- 素手・蹴り・噛みつき（character::AddPrimitiveHitMessage） ----
PV = [('hit', 'hits', '殴った'), ('critically hit', 'critically hits', '会心の一撃で殴った'),
      ('kick', 'kicks', '蹴った'), ('critically kick', 'critically kicks', '会心の一撃で蹴った'),
      ('bite', 'bites', '噛みついた'), ('critically bite', 'critically bites', '会心の一撃で噛みついた'),
      ('touch', 'touches', '触れた'), ('critically touch', 'critically touches', '会心の一撃で触れた'),
      ('peck', 'pecks', 'ついばんだ'), ('critically peck', 'critically pecks', '会心の一撃でついばんだ'),
      ('vomit acidous blood at', 'vomits acidous blood at', '酸の血を吐きかけた'),
      ('vomit very acidous blood at', 'vomits very acidous blood at', '強い酸の血を吐きかけた'),
      ('emit psi waves at', 'emits psi waves at', '精神波を放った'),
      ('emit powerful psi waves at', 'emits powerful psi waves at', '強烈な精神波を放った')]
for v1, v3, vj in PV:
    obj = 'に' if vj.endswith(('ついた', 'かけた', '放った', '触れた')) else 'を'
    if vj.startswith('会心') and '噛み' in vj: obj = 'に'
    if vj.startswith('会心') and '触れ' in vj: obj = 'に'
    t('You %s {0}!' % v1, 'あなたは{0}%s%s！' % (obj, vj))
    t('You %s {0} in the {1}!' % v1, 'あなたは{0}の{1}%s%s！' % (obj, vj))
    t('{0} %s you!' % v3, '{0}はあなた%s%s！' % (obj, vj))
    t('{0} %s you in the {1}!' % v3, '{0}はあなたの{1}%s%s！' % (obj, vj))
    t('{0} %s {1}!' % v3, '{0}は{1}%s%s！' % (obj, vj))
    t('{0} %s {1} in the {2}!' % v3, '{0}は{1}の{2}%s%s！' % (obj, vj))

# ---- 外れ・防御 ----
t('{0} misses you!', '{0}の攻撃は外れた！')
t('You miss {0}!', 'あなたの攻撃は{0}に当たらなかった！')
t('{0} misses {1}!', '{0}の攻撃は{1}に当たらなかった！')
for part, pj in (('block', '防いだ'), ('partially block', '一部防いだ')):
    t('You manage to %s the {0} with your {1}!' % part, 'あなたは{1}で{0}を%s！' % pj)
    t('{0} manages to %s the {1} with {2} {3}!' % part, '{0}は{3}で{1}を%s！' % pj)
    t('Something manages to %s the {0} with something!' % part, '何かが何かで{0}を%s！' % pj)
# 攻撃の名詞（HitNoun）
for en, ja in (('attack', '攻撃'), ('kick', '蹴り'), ('bite', '噛みつき'), ('hit', '打撃'), ('strike', '打撃'), ('slash', '斬撃'), ('stab', '突き')):
    WORDS[en] = ja

# ---- 体の部位 ----
for en, ja in (('head', '頭'), ('torso', '胴'), ('right arm', '右腕'), ('left arm', '左腕'), ('groin', '股間'),
               ('right leg', '右脚'), ('left leg', '左脚'), ('arm', '腕'), ('leg', '脚'), ('body', '体'),
               ('right hand', '右手'), ('left hand', '左手'), ('tail', '尻尾'), ('wing', '翼'), ('wings', '翼')):
    WORDS[en] = ja

# ---- 代名詞（穴に入ったとき） ----
for en, ja in (('you', 'あなた'), ('You', 'あなた'), ('your', 'あなたの'), ('Your', 'あなたの'), ('yourself', 'あなた自身'),
               ('he', '彼'), ('she', '彼女'), ('it', 'それ'), ('He', '彼'), ('She', '彼女'), ('It', 'それ'),
               ('him', '彼'), ('her', '彼女'), ('his', ''), ('its', ''), ('His', ''), ('Its', ''), ('their', ''),
               ('they', '彼ら'), ('them', '彼ら'), ('something', '何か'), ('Something', '何か'), ('someone', '誰か')):
    WORDS[en] = ja

# ---- 名詞句のつなぎ（text.c の CONN と対。{X} 頭の名詞 {Y} 付く方 {N} 数） ----
NP = {}
for k, v in (('#inscribed', '「{Y}」と刻まれた{X}'), ('#named', '{Y}という名の{X}'), ('#polymorphed', '{Y}に変身した{X}'),
             ('#covered', '{Y}にまみれた{X}'), ('#little', '{Y}がほんの少し入った{X}'), ('#bit', '{Y}が少し入った{X}'),
             ('#some', '{Y}が入った{X}'), ('#half', '{Y}が半分入った{X}'), ('#well', '{Y}がたっぷり入った{X}'),
             ('#almost', '{Y}がほぼ満杯の{X}'), ('#full', '{Y}入りの{X}'), ('#onfire', '燃えている{X}'),
             ('#relation', '{X}の関係'), ('#differences', '{X}の違い'), ('#similarities', '{X}の共通点'),
             ('#your', 'あなたの{X}'), ('#his', '{X}'), ('#and', '{X}と{Y}'), ('#comma', '{X}、{Y}'),
             ('#of', '{Y}の{X}'), ('#on', '{Y}の上の{X}'), ('#with', '{Y}付きの{X}'), ('#poss', '{X}の{Y}'), ('#the', '{Y}の{X}'),
             ('#count', '{X}{N}個'), ('#count_c', '{X}{N}体')):
    WORDS[k] = v
# 名前に付く状態（id::AddName の前置き）
for en, ja in (('slightly rusted', '少し錆びた'), ('rusted', '錆びた'), ('very rusted', 'ひどく錆びた'),
               ('slightly burnt', '少し焦げた'), ('moderately burnt', '焦げた'), ('heavily burnt', 'ひどく焦げた'),
               ('hasted', '加速した'), ('slowed', '減速した'), ('severed', '切り離された'), ('broken', '壊れた'),
               ('torn', '破れた'), ('empty', '空の'), ('active', '作動中の'), ('burning', '燃えている'), ('locked', '鍵の掛かった'),
               ('different types of blood', 'さまざまな血'), ('a lot of liquids', 'たくさんの液体'), ('broken lock', '壊れた錠'),
               ('lock', '錠'), ('pair of', ''), ('many items', 'たくさんの品物')):
    WORDS[en] = ja
    NP[en] = 'A' if en == 'pair of' or not en.endswith(('blood', 'liquids', 'lock', 'items')) else 'N'

os.makedirs(os.path.join(ROOT, 'work', 'data'), exist_ok=True)
json.dump(NP, open(os.path.join(ROOT, 'work', 'data', 'core_np.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
json.dump(T, open(os.path.join(ROOT, 'work', 'data', 'core_tmpl.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
json.dump(WORDS, open(os.path.join(ROOT, 'work', 'data', 'core_words.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
print(len(T), 'templates', len(WORDS), 'words')
