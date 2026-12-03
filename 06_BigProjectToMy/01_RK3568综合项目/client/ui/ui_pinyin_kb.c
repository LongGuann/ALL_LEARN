/**
 * @file    ui_pinyin_kb.c
 * @brief   默认中文拼音输入软键盘封装组件实现
 * @details 1. 内置完整 A-Z 简体中文高频拼音词库，确保常用简体字优先呈现；
 *          2. 创建时默认启用 26 键中文拼音模式（LV_IME_PINYIN_MODE_K26 + 小写字母键盘），
 *             用户点击“中文/EN”按钮即可随时在中英文间切换；
 *          3. 候选条统一嵌入键盘顶部独立工具条内，彻底兼容 Flex 与绝对定位布局；
 *          4. 支持空格键快速上屏第一个候选汉字，以及隐藏/切换输入框时自动清理未提交拼音状态。
 */

#include "ui_pinyin_kb.h"

#include <stdlib.h>
#include <string.h>

#include "src/widgets/ime/lv_ime_pinyin_private.h"
#include "storage/font_loader.h"
#include "ui_anim.h"
#include "ui_theme.h"

/* 软键盘外层复合对象结构体定义 */
struct ui_pinyin_kb_s {
    lv_obj_t     *wrap;            /* wrap: 外层纵向容器（顶部候选栏 + 底部键盘） */
    lv_obj_t     *ime_bar;         /* ime_bar: 顶部 42px 中/英切换与候选词容器栏 */
    lv_obj_t     *mode_btn;        /* mode_btn: 左侧「中文 / EN」模式切换按钮 */
    lv_obj_t     *mode_lbl;        /* mode_lbl: 模式按钮内部文案标签 */
    lv_obj_t     *cand_holder;     /* cand_holder: 右侧候选面板与提示文案承载容器 */
    lv_obj_t     *hint_lbl;        /* hint_lbl: 无待选拼音时显示的输入模式提示标签 */
    lv_obj_t     *kb;              /* kb: 底部 210px 标准 LVGL 软键盘控件 */
    lv_obj_t     *ime;             /* ime: 绑定到 kb 的 lv_ime_pinyin 输入法对象 */
    lv_obj_t     *cand_panel;      /* cand_panel: lv_ime_pinyin 生成的汉字候选按钮矩阵 */
    bool          zh_enabled;      /* zh_enabled: true=中文拼音输入（默认），false=英文直输 */
    lv_event_cb_t ready_cancel_cb; /* ready_cancel_cb: 上层注册的确认/取消回调 */
    void         *user_data;       /* user_data: 上层透传用户数据 */
};

/*
 * 简体中文常用全拼词库（严格按首字母 a-z 升序分组，同前缀短音节置前，全部为标准 3 字节 UTF-8 简体汉字）
 */
static lv_pinyin_dict_t g_zh_cn_pinyin_dict[] = {
    { "a",      "啊阿呵嗄腌" },
    { "ai",     "爱哀挨矮艾碍癌哎" },
    { "an",     "安按暗案岸俺氨鞍" },
    { "ang",    "昂肮盎" },
    { "ao",     "奥傲熬凹袄澳敖" },
    { "ba",     "把吧爸八巴拔罢霸坝芭疤" },
    { "bai",    "白百摆败拜柏掰" },
    { "ban",    "半办班般版板搬扮伴颁斑" },
    { "bang",   "帮棒旁绑榜邦磅膀" },
    { "bao",    "包保报抱宝薄暴爆饱剥堡" },
    { "bei",    "被北备背杯悲辈倍贝碑" },
    { "ben",    "本奔笨苯" },
    { "beng",   "崩蹦泵绷迸" },
    { "bi",     "比必笔避闭鼻彼币壁碧秘毕" },
    { "bian",   "变边便编遍辨辩鞭扁贬" },
    { "biao",   "表标彪飙镖" },
    { "bie",    "别憋瘪鳖" },
    { "bin",    "宾滨彬濒频" },
    { "bing",   "并病冰兵饼柄秉" },
    { "bo",     "波博播伯拨薄泊勃玻驳" },
    { "bu",     "不部步布补捕怖簿哺" },
    { "ca",     "擦拆嚓" },
    { "cai",    "才菜采彩猜财材裁踩" },
    { "can",    "参残餐惨灿蚕惭" },
    { "cang",   "藏仓苍沧舱" },
    { "cao",    "草操曹槽糙" },
    { "ce",     "测策侧册厕" },
    { "cen",    "参岑涔" },
    { "ceng",   "曾层蹭" },
    { "cha",    "查差茶插察叉岔刹" },
    { "chai",   "拆柴差钗" },
    { "chan",   "产禅缠颤铲阐馋" },
    { "chang",  "长常场厂唱尝畅昌肠偿" },
    { "chao",   "超朝潮炒吵抄巢钞" },
    { "che",    "车彻撤扯澈" },
    { "chen",   "陈沉晨称趁尘臣衬" },
    { "cheng",  "成城程称乘承诚撑橙澄" },
    { "chi",    "吃持尺迟池赤翅齿痴斥" },
    { "chong",  "重充冲虫崇宠涌" },
    { "chou",   "抽愁筹丑臭仇酬稠" },
    { "chu",    "出处初除触储厨楚础畜" },
    { "chuai",  "揣踹" },
    { "chuan",  "传穿船川串喘" },
    { "chuang", "创窗床闯疮" },
    { "chui",   "吹垂锤炊" },
    { "chun",   "春纯唇醇蠢" },
    { "chuo",   "戳绰辍" },
    { "ci",     "次此词辞刺磁慈瓷茨" },
    { "cong",   "从聪葱匆丛" },
    { "cou",    "凑" },
    { "cu",     "粗促醋簇" },
    { "cuan",   "窜篡攒" },
    { "cui",    "催脆翠摧粹" },
    { "cun",    "存村寸" },
    { "cuo",    "错措搓挫撮" },
    { "da",     "大打达答搭瘩" },
    { "dai",    "带代待戴袋贷呆歹" },
    { "dan",    "但单担淡蛋弹诞胆丹旦" },
    { "dang",   "当党挡档荡铛" },
    { "dao",    "到道导倒刀岛盗稻捣" },
    { "de",     "的得德底" },
    { "dei",    "得" },
    { "deng",   "等灯登凳邓澄" },
    { "di",     "地第低底弟帝敌抵滴递" },
    { "dian",   "点电店典垫颠殿淀" },
    { "diao",   "调掉吊雕钓叼" },
    { "die",    "跌叠蝶爹碟谍" },
    { "ding",   "定顶订盯钉鼎丁" },
    { "diu",    "丢" },
    { "dong",   "动东冬懂洞冻董栋" },
    { "dou",    "都斗豆抖逗陡兜" },
    { "du",     "度读都独毒堵肚渡督赌" },
    { "duan",   "段短断端锻缎" },
    { "dui",    "对队堆兑" },
    { "dun",    "顿盾蹲吨钝敦" },
    { "duo",    "多朵躲夺堕舵哆" },
    { "e",      "饿恶额鹅俄哦呃扼" },
    { "en",     "嗯恩" },
    { "er",     "而二儿耳尔饵" },
    { "fa",     "发法罚乏伐阀" },
    { "fan",    "反饭烦翻凡范犯返番繁" },
    { "fang",   "方放房防访仿芳纺" },
    { "fei",    "非飞费肥废肺啡菲" },
    { "fen",    "分份粉纷奋愤氛坟" },
    { "feng",   "风封丰峰疯锋缝蜂逢凤" },
    { "fo",     "佛" },
    { "fou",    "否" },
    { "fu",     "服副复负福付府富父夫妇附幅符扶" },
    { "ga",     "嘎尬" },
    { "gai",    "该改盖概钙丐" },
    { "gan",    "感干敢赶甘肝杆柑" },
    { "gang",   "刚钢港岗纲缸杠" },
    { "gao",    "高告搞稿膏糕羔" },
    { "ge",     "个各歌格哥割隔革阁鸽" },
    { "gei",    "给" },
    { "gen",    "跟根亘" },
    { "geng",   "更耕梗颈羹" },
    { "gong",   "工公功共供攻宫弓贡巩" },
    { "gou",    "够狗购构沟勾钩" },
    { "gu",     "古故鼓固股顾姑孤谷骨估" },
    { "gua",    "挂瓜刮寡卦" },
    { "guai",   "怪乖拐" },
    { "guan",   "关管观官馆惯冠灌罐" },
    { "guang",  "光广逛" },
    { "gui",    "贵规归鬼柜轨桂跪龟" },
    { "gun",    "滚棍" },
    { "guo",    "国过果锅郭裹" },
    { "ha",     "哈蛤" },
    { "hai",    "还海害孩嗨骇" },
    { "han",    "汉寒含喊汗旱函韩" },
    { "hang",   "行航杭巷" },
    { "hao",    "好号毫豪浩耗郝" },
    { "he",     "和合河喝何核盒荷贺赫" },
    { "hei",    "黑嘿" },
    { "hen",    "很狠恨痕" },
    { "heng",   "横恒衡哼亨" },
    { "hong",   "红宏洪轰虹鸿哄" },
    { "hou",    "后候厚猴喉侯" },
    { "hu",     "护湖呼户互忽虎糊胡壶狐" },
    { "hua",    "话化花画划华滑哗" },
    { "huai",   "坏怀淮槐" },
    { "huan",   "换还欢环缓幻唤患" },
    { "huang",  "黄皇慌荒晃谎煌" },
    { "hui",    "会回挥灰毁汇惠辉慧悔" },
    { "hun",    "婚混魂昏浑" },
    { "huo",    "活火或货获伙祸惑豁" },
    { "i",      "" },
    { "ji",     "机记及几己既集技级极急计季寄际纪基击激积挤鸡绩继" },
    { "jia",    "家加假价架甲佳夹驾嫁嘉" },
    { "jian",   "见间件建简坚减检渐剑健肩尖监践兼" },
    { "jiang",  "将讲江降奖姜疆蒋浆" },
    { "jiao",   "叫教交角较脚觉焦胶骄娇浇" },
    { "jie",    "接解界结节姐借介届街杰洁截阶" },
    { "jin",    "进今近金紧仅尽禁斤筋劲津" },
    { "jing",   "经精京静景境警敬竞镜惊净井" },
    { "jiong",  "窘炯" },
    { "jiu",    "就久九酒究救旧纠舅" },
    { "ju",     "局具句居举据距聚拒剧巨俱菊" },
    { "juan",   "卷捐倦绢圈" },
    { "jue",    "觉决绝掘爵倔" },
    { "jun",    "军均君菌俊峻" },
    { "ka",     "卡咖喀" },
    { "kai",    "开凯慨楷" },
    { "kan",    "看刊砍堪勘坎" },
    { "kang",   "康抗扛慷炕" },
    { "kao",    "考靠烤拷" },
    { "ke",     "可科客课克刻颗渴壳咳棵" },
    { "ken",    "肯恳啃垦" },
    { "keng",   "坑吭" },
    { "kong",   "空控恐孔" },
    { "kou",    "口扣寇抠" },
    { "ku",     "苦库哭酷裤枯" },
    { "kua",    "跨夸垮挎" },
    { "kuai",   "快块筷会" },
    { "kuan",   "宽款" },
    { "kuang",  "况狂框矿旷筐" },
    { "kui",    "亏愧溃魁窥" },
    { "kun",    "困昆捆" },
    { "kuo",    "扩阔括廓" },
    { "la",     "拉啦辣落腊垃" },
    { "lai",    "来赖莱" },
    { "lan",    "蓝兰烂懒览拦栏篮揽" },
    { "lang",   "浪狼朗廊郎" },
    { "lao",    "老劳牢捞涝佬" },
    { "le",     "了乐勒" },
    { "lei",    "类累雷泪蕾垒" },
    { "leng",   "冷愣棱" },
    { "li",     "里力理立利离礼丽历例励李粒厉璃" },
    { "lia",    "俩" },
    { "lian",   "连联练脸恋链廉帘莲" },
    { "liang",  "两量良亮凉粮梁辆" },
    { "liao",   "料聊疗辽了廖" },
    { "lie",    "列烈裂猎劣" },
    { "lin",    "林临邻淋磷琳" },
    { "ling",   "领另令灵零龄铃凌" },
    { "liu",    "流留六刘柳溜" },
    { "long",   "龙隆笼拢聋" },
    { "lou",    "楼漏露陋搂" },
    { "lu",     "路录陆炉露鹿鲁卢芦律" },
    { "luan",   "乱卵" },
    { "lue",    "略掠" },
    { "lun",    "论轮伦仑" },
    { "luo",    "落罗络洛螺逻" },
    { "lv",     "绿旅律虑履铝" },
    { "ma",     "吗妈马嘛骂码麻" },
    { "mai",    "买卖麦脉埋迈" },
    { "man",    "满慢漫蛮曼瞒" },
    { "mang",   "忙盲茫芒" },
    { "mao",    "猫毛冒帽貌贸矛茅" },
    { "me",     "么" },
    { "mei",    "没美每妹煤梅媒眉枚霉" },
    { "men",    "们门闷" },
    { "meng",   "梦猛蒙盟萌孟" },
    { "mi",     "米密秘迷蜜谜觅" },
    { "mian",   "面免棉眠绵勉缅" },
    { "miao",   "秒妙描苗庙瞄" },
    { "mie",    "灭蔑" },
    { "min",    "民敏闽皿" },
    { "ming",   "明名命鸣铭冥" },
    { "miu",    "谬" },
    { "mo",     "模末摸磨默魔莫膜墨脉" },
    { "mou",    "某谋" },
    { "mu",     "目母木幕墓牧慕穆" },
    { "na",     "那拿哪纳呐娜" },
    { "nai",    "奶耐乃奈" },
    { "nan",    "难男南楠" },
    { "nang",   "囊" },
    { "nao",    "脑闹恼挠" },
    { "ne",     "呢哪" },
    { "nei",    "内那" },
    { "nen",    "嫩" },
    { "neng",   "能" },
    { "ni",     "你呢泥拟逆妮尼" },
    { "nian",   "年念粘燃碾" },
    { "niang",  "娘酿" },
    { "niao",   "鸟尿" },
    { "nie",    "捏镍" },
    { "nin",    "您" },
    { "ning",   "宁凝拧柠" },
    { "niu",    "牛扭纽钮" },
    { "nong",   "农浓弄" },
    { "nu",     "努怒奴" },
    { "nuan",   "暖" },
    { "nue",    "虐疟" },
    { "nuo",    "诺挪糯" },
    { "nv",     "女" },
    { "o",      "哦噢喔" },
    { "ou",     "欧偶呕鸥藕" },
    { "pa",     "怕爬拍帕趴扒" },
    { "pai",    "拍排派牌徘" },
    { "pan",    "判盘盼攀叛潘" },
    { "pang",   "旁胖庞磅" },
    { "pao",    "跑泡炮抛袍" },
    { "pei",    "配陪培佩赔" },
    { "pen",    "喷盆" },
    { "peng",   "朋碰棚捧蓬膨" },
    { "pi",     "批皮疲啤脾匹劈屁辟" },
    { "pian",   "片偏骗篇便" },
    { "piao",   "票飘漂瓢" },
    { "pie",    "撇瞥" },
    { "pin",    "品拼频贫聘" },
    { "ping",   "平评瓶凭屏苹坪" },
    { "po",     "破迫坡泼颇婆魄" },
    { "pou",    "剖" },
    { "pu",     "普铺扑葡朴谱瀑" },
    { "qi",     "起其期气七奇企器妻齐弃骑旗启棋" },
    { "qia",    "恰卡掐" },
    { "qian",   "前千钱签浅欠牵铅谦潜" },
    { "qiang",  "强抢墙枪腔" },
    { "qiao",   "桥巧敲悄瞧乔翘" },
    { "qie",    "切且窃怯" },
    { "qin",    "亲琴勤侵秦禽寝" },
    { "qing",   "请情清青轻晴庆倾氢" },
    { "qiong",  "穷琼" },
    { "qiu",    "球求秋丘" },
    { "qu",     "去区取曲趣驱渠屈趋" },
    { "quan",   "全权劝圈泉拳犬券" },
    { "que",    "却确缺雀" },
    { "qun",    "群裙" },
    { "ran",    "然燃染" },
    { "rang",   "让嚷壤" },
    { "rao",    "绕扰饶" },
    { "re",     "热惹" },
    { "ren",    "人认任忍仁韧刃" },
    { "reng",   "仍扔" },
    { "ri",     "日" },
    { "rong",   "容荣融熔绒" },
    { "rou",    "肉柔揉" },
    { "ru",     "如入乳辱儒" },
    { "ruan",   "软阮" },
    { "rui",    "瑞锐蕊" },
    { "run",    "润闰" },
    { "ruo",    "若弱" },
    { "sa",     "撒洒萨" },
    { "sai",    "赛塞腮" },
    { "san",    "三散伞" },
    { "sang",   "桑丧嗓" },
    { "sao",    "扫骚嫂" },
    { "se",     "色涩瑟" },
    { "sen",    "森" },
    { "seng",   "僧" },
    { "sha",    "沙杀啥傻纱刹" },
    { "shai",   "晒筛" },
    { "shan",   "山善闪衫扇删陕" },
    { "shang",  "上商伤赏尚" },
    { "shao",   "少烧稍绍哨勺" },
    { "she",    "设社射涉舍舌蛇摄" },
    { "shei",   "谁" },
    { "shen",   "什身深神审申伸甚慎" },
    { "sheng",  "生声省胜升圣盛绳剩" },
    { "shi",    "是时事十使世实市师式始视试识食石失室示史适" },
    { "shou",   "手收受首守售授瘦兽" },
    { "shu",    "书数树属术输熟束叔舒蔬鼠暑" },
    { "shua",   "刷耍" },
    { "shuai",  "帅摔率衰" },
    { "shuan",  "栓拴" },
    { "shuang", "双爽霜" },
    { "shui",   "水睡谁税" },
    { "shun",   "顺瞬" },
    { "shuo",   "说硕烁" },
    { "si",     "四思司死私似丝寺斯撕" },
    { "song",   "送松宋诵颂" },
    { "sou",    "搜艘嗽" },
    { "su",     "素速诉苏宿俗肃塑" },
    { "suan",   "算酸蒜" },
    { "sui",    "岁随虽碎遂穗" },
    { "sun",    "损孙笋" },
    { "suo",    "所锁缩索" },
    { "ta",     "他她它踏塔塌" },
    { "tai",    "太台态抬泰胎" },
    { "tan",    "谈探弹叹摊炭贪坛滩" },
    { "tang",   "糖汤堂躺唐趟" },
    { "tao",    "套逃讨陶桃涛掏" },
    { "te",     "特" },
    { "teng",   "疼腾藤" },
    { "ti",     "体提题替梯踢啼" },
    { "tian",   "天田甜添填" },
    { "tiao",   "条跳调挑" },
    { "tie",    "铁贴帖" },
    { "ting",   "听停厅庭挺亭" },
    { "tong",   "同通统痛童铜筒" },
    { "tou",    "头投透偷" },
    { "tu",     "图土突途涂吐兔徒" },
    { "tuan",   "团" },
    { "tui",    "推退腿" },
    { "tun",    "吞屯豚" },
    { "tuo",    "拖脱托妥拓驼" },
    { "u",      "" },
    { "v",      "" },
    { "wa",     "挖娃哇瓦袜蛙" },
    { "wai",    "外歪" },
    { "wan",    "完万晚玩湾碗弯顽丸" },
    { "wang",   "王网望忘往亡旺汪" },
    { "wei",    "为位未维委微味围伟危尾卫威唯" },
    { "wen",    "文问温稳闻吻纹" },
    { "weng",   "翁嗡" },
    { "wo",     "我握卧窝沃" },
    { "wu",     "无五物务武午舞屋误污雾乌悟" },
    { "xi",     "西系喜细习息洗希吸戏夕惜席袭溪" },
    { "xia",    "下夏吓狭峡霞瞎虾" },
    { "xian",   "现先线显限险鲜县献闲仙贤" },
    { "xiang",  "想向像香响项相乡享箱祥" },
    { "xiao",   "小笑校消效晓销宵肖削" },
    { "xie",    "写些谢鞋协斜歇携械" },
    { "xin",    "新心信辛欣薪芯" },
    { "xing",   "行性星兴形幸醒姓型" },
    { "xiong",  "兄胸雄熊凶" },
    { "xiu",    "修休秀袖绣锈" },
    { "xu",     "需许续须序虚徐叙蓄" },
    { "xuan",   "选宣旋悬玄" },
    { "xue",    "学雪血削穴" },
    { "xun",    "讯寻训迅巡循旬" },
    { "ya",     "压呀亚牙雅鸭押芽" },
    { "yan",    "眼研言演严验沿烟延颜盐燕炎宴" },
    { "yang",   "样阳养洋扬央氧羊" },
    { "yao",    "要药摇咬邀腰耀妖遥" },
    { "ye",     "也业夜叶爷野页液" },
    { "yi",     "一以意已移医易议依艺亿义异益疑仪遗衣椅" },
    { "yin",    "因音引银印饮阴隐" },
    { "ying",   "应影英迎营硬映盈鹰" },
    { "yo",     "哟" },
    { "yong",   "用永拥勇泳涌咏" },
    { "you",    "有又由友游优右油邮幼犹幽诱" },
    { "yu",     "于与语育余雨鱼遇预宇玉羽愈域御欲" },
    { "yuan",   "元原院远员园愿源圆援缘" },
    { "yue",    "月越约阅乐跃" },
    { "yun",    "运云允韵晕孕" },
    { "za",     "杂砸咱" },
    { "zai",    "在再载灾栽宰" },
    { "zan",    "赞咱暂攒" },
    { "zang",   "脏藏葬" },
    { "zao",    "早造糟枣灶噪皂" },
    { "ze",     "则责择泽" },
    { "zei",    "贼" },
    { "zen",    "怎" },
    { "zeng",   "增曾赠" },
    { "zha",    "扎炸查眨闸渣" },
    { "zhai",   "摘窄债宅斋" },
    { "zhan",   "战站展占粘盏斩" },
    { "zhang",  "长张章账涨掌丈障" },
    { "zhao",   "找照招着赵召罩" },
    { "zhe",    "这着者折遮哲" },
    { "zhen",   "真阵针镇震珍诊枕" },
    { "zheng",  "正政整争证征症挣蒸" },
    { "zhi",    "之只知制直指至治质值支志织纸止职执植智" },
    { "zhong",  "中重种终众忠钟肿" },
    { "zhou",   "周州洲舟轴昼皱" },
    { "zhu",    "主住助注柱著祝筑逐猪竹珠煮" },
    { "zhua",   "抓爪" },
    { "zhuai",  "拽" },
    { "zhuan",  "专转赚砖撰" },
    { "zhuang", "装状撞庄妆壮" },
    { "zhui",   "追坠缀" },
    { "zhun",   "准" },
    { "zhuo",   "桌着捉卓拙" },
    { "zi",     "子自字资紫滋仔咨" },
    { "zong",   "总宗综棕踪纵" },
    { "zou",    "走奏揍" },
    { "zu",     "组足族祖阻租卒" },
    { "zuan",   "钻" },
    { "zui",    "最嘴罪醉" },
    { "zun",    "尊遵" },
    { "zuo",    "做作坐左座昨" },
    { NULL,     NULL }
};

/**
 * @brief  清空 lv_ime_pinyin 内部尚未提交的拼音输入缓存并隐藏候选栏
 * @param  pkb  中文拼音软键盘句柄
 */
static void clear_pending_pinyin(ui_pinyin_kb_t *pkb)
{
    if (!pkb || !pkb->ime) return;
    lv_ime_pinyin_t *ime = (lv_ime_pinyin_t *)pkb->ime;
    ime->ta_count = 0;
    ime->cand_num = 0;
    ime->py_page  = 0;
    memset(ime->input_char, 0, sizeof(ime->input_char));
    if (pkb->cand_panel) {
        lv_obj_set_hidden(pkb->cand_panel, true);
    }
}

/**
 * @brief  根据当前中/英模式与全局主题刷新顶部栏按钮文案与提示语
 * @param  pkb  中文拼音软键盘句柄
 */
static void refresh_mode_ui(ui_pinyin_kb_t *pkb)
{
    if (!pkb) return;
    const ui_theme_preset_t *th = ui_theme_current();

    if (pkb->mode_btn) {
        lv_obj_set_style_bg_color(pkb->mode_btn,
                                  lv_color_hex(pkb->zh_enabled ? th->primary : UI_COLOR_SURFACE), 0);
        lv_obj_set_style_border_color(pkb->mode_btn,
                                      lv_color_hex(pkb->zh_enabled ? th->primary : UI_COLOR_BORDER_DARK), 0);
    }
    if (pkb->mode_lbl) {
        lv_label_set_text(pkb->mode_lbl, pkb->zh_enabled ? "中文" : "EN");
        lv_obj_set_style_text_color(pkb->mode_lbl,
                                    lv_color_hex(pkb->zh_enabled ? UI_COLOR_WHITE : UI_COLOR_INK), 0);
    }
    if (pkb->hint_lbl) {
        lv_label_set_text(pkb->hint_lbl,
                          pkb->zh_enabled
                              ? "中文拼音 · 点击字母键后在上方选字（点左侧可切英文）"
                              : "英文直输模式 · 点击左侧「EN」切回中文拼音");
    }
}

/**
 * @brief  左侧「中文 / EN」按钮点击回调
 */
static void on_mode_btn_clicked(lv_event_t *e)
{
    ui_pinyin_kb_t *pkb = (ui_pinyin_kb_t *)lv_event_get_user_data(e);
    if (!pkb) return;
    ui_pinyin_kb_set_chinese(pkb, !pkb->zh_enabled);
}

/**
 * @brief  监听软键盘按键值变化（处理空格首字上屏及大小写/符号切换后的状态同步）
 */
static void on_kb_value_changed(lv_event_t *e)
{
    ui_pinyin_kb_t *pkb = (ui_pinyin_kb_t *)lv_event_get_user_data(e);
    if (!pkb || !pkb->kb || !pkb->ime) return;

    uint16_t btn_id = lv_buttonmatrix_get_selected_button(pkb->kb);
    if (btn_id == LV_BUTTONMATRIX_BUTTON_NONE) return;
    const char *txt = lv_buttonmatrix_get_button_text(pkb->kb, btn_id);
    if (!txt) return;

    /* 空格键快捷选字：中文模式下若有待选汉字，自动用首个候选字替换已输入拼音与刚插入的空格 */
    if (pkb->zh_enabled && strcmp(txt, " ") == 0) {
        lv_ime_pinyin_t *ime = (lv_ime_pinyin_t *)pkb->ime;
        if (ime->ta_count > 0) {
            lv_obj_t *ta = lv_keyboard_get_textarea(pkb->kb);
            if (ta && pkb->cand_panel && !lv_obj_is_hidden(pkb->cand_panel)) {
                const char *first = lv_buttonmatrix_get_button_text(pkb->cand_panel, 1);
                if (first && first[0] != '\0' && first[0] != ' ') {
                    /* 删除刚刚输入的空格 + 已输入的拼音字母 */
                    for (uint16_t i = 0; i <= ime->ta_count; i++) {
                        lv_textarea_delete_char(ta);
                    }
                    lv_textarea_add_text(ta, first);
                }
            }
            clear_pending_pinyin(pkb);
        }
    }
}

/**
 * @brief  转发键盘 LV_EVENT_READY / LV_EVENT_CANCEL 并在触发前清理残留拼音
 */
static void on_kb_ready_cancel(lv_event_t *e)
{
    ui_pinyin_kb_t *pkb = (ui_pinyin_kb_t *)lv_event_get_user_data(e);
    if (!pkb) return;
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
        clear_pending_pinyin(pkb);
        if (pkb->ready_cancel_cb) {
            lv_event_t fwd = *e;
            fwd.user_data = pkb->user_data;
            pkb->ready_cancel_cb(&fwd);
        }
    }
}

ui_pinyin_kb_t *ui_pinyin_kb_create(lv_obj_t *parent, lv_event_cb_t ready_cancel_cb, void *user_data)
{
    if (!parent) return NULL;

    ui_pinyin_kb_t *pkb = (ui_pinyin_kb_t *)calloc(1, sizeof(ui_pinyin_kb_t));
    if (!pkb) return NULL;

    pkb->zh_enabled      = true; /* 默认开启中文拼音输入 */
    pkb->ready_cancel_cb = ready_cancel_cb;
    pkb->user_data       = user_data;

    /* 1. 外层复合容器（高度 252px = 42px 顶部候选条 + 210px 软键盘） */
    pkb->wrap = lv_obj_create(parent);
    lv_obj_set_size(pkb->wrap, LV_PCT(100), 252);
    lv_obj_set_style_bg_color(pkb->wrap, lv_color_hex(UI_COLOR_SIDEBAR), 0);
    lv_obj_set_style_border_color(pkb->wrap, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(pkb->wrap, 1, 0);
    lv_obj_set_style_border_side(pkb->wrap, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_radius(pkb->wrap, 0, 0);
    lv_obj_set_style_pad_all(pkb->wrap, 0, 0);
    lv_obj_set_style_pad_row(pkb->wrap, 0, 0);
    lv_obj_set_flex_flow(pkb->wrap, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(pkb->wrap, false);
    lv_obj_set_hidden(pkb->wrap, true);

    /* 2. 顶部 42px IME 工具栏（左侧「中文/EN」切换键 + 右侧候选词条） */
    pkb->ime_bar = lv_obj_create(pkb->wrap);
    lv_obj_set_size(pkb->ime_bar, LV_PCT(100), 42);
    lv_obj_set_style_bg_color(pkb->ime_bar, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_border_color(pkb->ime_bar, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(pkb->ime_bar, 1, 0);
    lv_obj_set_style_border_side(pkb->ime_bar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_radius(pkb->ime_bar, 0, 0);
    lv_obj_set_style_pad_hor(pkb->ime_bar, 10, 0);
    lv_obj_set_style_pad_ver(pkb->ime_bar, 4, 0);
    lv_obj_set_style_pad_column(pkb->ime_bar, 10, 0);
    lv_obj_set_flex_flow(pkb->ime_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pkb->ime_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(pkb->ime_bar, false);

    pkb->mode_btn = lv_button_create(pkb->ime_bar);
    lv_obj_set_size(pkb->mode_btn, 58, 30);
    lv_obj_set_style_radius(pkb->mode_btn, 8, 0);
    lv_obj_set_style_border_width(pkb->mode_btn, 1, 0);
    lv_obj_set_style_shadow_width(pkb->mode_btn, 0, 0);
    lv_obj_set_click_focusable(pkb->mode_btn, false);
    lv_obj_add_event_cb(pkb->mode_btn, on_mode_btn_clicked, LV_EVENT_CLICKED, pkb);

    pkb->mode_lbl = lv_label_create(pkb->mode_btn);
    lv_obj_set_style_text_font(pkb->mode_lbl, font_zh_14(), 0);
    lv_obj_center(pkb->mode_lbl);

    pkb->cand_holder = lv_obj_create(pkb->ime_bar);
    lv_obj_set_flex_grow(pkb->cand_holder, 1);
    lv_obj_set_height(pkb->cand_holder, 34);
    lv_obj_set_style_bg_opa(pkb->cand_holder, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pkb->cand_holder, 0, 0);
    lv_obj_set_style_pad_all(pkb->cand_holder, 0, 0);
    lv_obj_set_scrollable(pkb->cand_holder, false);

    pkb->hint_lbl = lv_label_create(pkb->cand_holder);
    lv_obj_set_style_text_font(pkb->hint_lbl, font_zh_14(), 0);
    lv_obj_set_style_text_color(pkb->hint_lbl, lv_color_hex(UI_COLOR_SUBTLE), 0);
    lv_obj_align(pkb->hint_lbl, LV_ALIGN_LEFT_MID, 4, 0);

    /* 3. 底部 210px 标准键盘（默认小写字母布局，配合 26 键拼音输入） */
    pkb->kb = lv_keyboard_create(pkb->wrap);
    lv_obj_set_size(pkb->kb, LV_PCT(100), 210);
    lv_keyboard_set_mode(pkb->kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_obj_set_style_text_font(pkb->kb, font_zh_16(), 0);
    lv_obj_set_style_bg_color(pkb->kb, lv_color_hex(UI_COLOR_SIDEBAR), 0);

    /* 4. 挂载 LVGL 中文拼音 IME 并加载简体中文词库 */
    pkb->ime = lv_ime_pinyin_create(pkb->wrap);
    lv_obj_set_style_text_font(pkb->ime, font_zh_16(), 0);
    lv_ime_pinyin_set_dict(pkb->ime, g_zh_cn_pinyin_dict);
    lv_ime_pinyin_set_keyboard(pkb->ime, pkb->kb);
    lv_ime_pinyin_set_mode(pkb->ime, LV_IME_PINYIN_MODE_K26);

    /* 将候选面板重新挂载到顶部候选槽中，避免破坏 Flex 布局并赋予高对比度简体中文字体样式 */
    pkb->cand_panel = lv_ime_pinyin_get_cand_panel(pkb->ime);
    if (pkb->cand_panel) {
        lv_obj_set_parent(pkb->cand_panel, pkb->cand_holder);
        lv_obj_set_size(pkb->cand_panel, LV_PCT(100), LV_PCT(100));
        lv_obj_align(pkb->cand_panel, LV_ALIGN_CENTER, 0, 0);
        lv_obj_set_style_bg_color(pkb->cand_panel, lv_color_hex(UI_COLOR_WHITE), 0);
        lv_obj_set_style_bg_opa(pkb->cand_panel, LV_OPA_COVER, 0);
        lv_obj_set_style_pad_all(pkb->cand_panel, 2, 0);
        lv_obj_set_style_pad_column(pkb->cand_panel, 4, 0);
        lv_obj_set_style_text_font(pkb->cand_panel, font_zh_16(), 0);
        lv_obj_set_style_text_color(pkb->cand_panel, lv_color_hex(UI_COLOR_INK), LV_PART_ITEMS);
        lv_obj_set_style_bg_color(pkb->cand_panel, lv_color_hex(UI_COLOR_SURFACE), LV_PART_ITEMS);
        lv_obj_set_style_bg_opa(pkb->cand_panel, LV_OPA_COVER, LV_PART_ITEMS);
        lv_obj_set_style_radius(pkb->cand_panel, 6, LV_PART_ITEMS);
        lv_obj_set_style_bg_color(pkb->cand_panel, ui_theme_soft_color(), LV_PART_ITEMS | LV_STATE_PRESSED);
        lv_obj_set_hidden(pkb->cand_panel, true);
    }

    /* 注册空格首字上屏及确认/取消转发回调（位于 lv_ime_pinyin_kb_event 之后执行） */
    lv_obj_add_event_cb(pkb->kb, on_kb_value_changed, LV_EVENT_VALUE_CHANGED, pkb);
    lv_obj_add_event_cb(pkb->kb, on_kb_ready_cancel, LV_EVENT_READY, pkb);
    lv_obj_add_event_cb(pkb->kb, on_kb_ready_cancel, LV_EVENT_CANCEL, pkb);

    refresh_mode_ui(pkb);
    return pkb;
}

void ui_pinyin_kb_show(ui_pinyin_kb_t *pkb, lv_obj_t *ta)
{
    if (!pkb || !pkb->wrap || !pkb->kb) return;
    bool was_hidden = lv_obj_is_hidden(pkb->wrap);
    clear_pending_pinyin(pkb);
    lv_keyboard_set_textarea(pkb->kb, ta);
    if (pkb->zh_enabled) {
        lv_ime_pinyin_set_mode(pkb->ime, LV_IME_PINYIN_MODE_K26);
        lv_keyboard_set_mode(pkb->kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    } else {
        lv_ime_pinyin_set_mode(pkb->ime, LV_IME_PINYIN_MODE_K9_NUMBER);
        lv_keyboard_set_mode(pkb->kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    }
    lv_obj_move_foreground(pkb->wrap);
    if (was_hidden) {
        ui_anim_slide_show(pkb->wrap, 0, 220, 200);
    } else {
        ui_anim_cancel(pkb->wrap);
        lv_obj_set_hidden(pkb->wrap, false);
    }
    refresh_mode_ui(pkb);
}

void ui_pinyin_kb_hide(ui_pinyin_kb_t *pkb)
{
    if (!pkb || !pkb->wrap) return;
    clear_pending_pinyin(pkb);
    ui_anim_slide_hide(pkb->wrap, 0, 220, 160, NULL);
}

void ui_pinyin_kb_set_chinese(ui_pinyin_kb_t *pkb, bool zh_enabled)
{
    if (!pkb || !pkb->ime || !pkb->kb) return;
    clear_pending_pinyin(pkb);
    pkb->zh_enabled = zh_enabled;
    if (zh_enabled) {
        lv_ime_pinyin_set_mode(pkb->ime, LV_IME_PINYIN_MODE_K26);
        lv_keyboard_set_mode(pkb->kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    } else {
        /* 切换到非 K26/K9 状态以旁路拼音拦截，但保持标准 26 键英文小写布局 */
        lv_ime_pinyin_set_mode(pkb->ime, LV_IME_PINYIN_MODE_K9_NUMBER);
        lv_keyboard_set_mode(pkb->kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    }
    refresh_mode_ui(pkb);
}

bool ui_pinyin_kb_is_chinese(const ui_pinyin_kb_t *pkb)
{
    return pkb ? pkb->zh_enabled : false;
}

void ui_pinyin_kb_apply_theme(ui_pinyin_kb_t *pkb)
{
    if (!pkb) return;
    refresh_mode_ui(pkb);
    if (pkb->cand_panel) {
        lv_obj_set_style_bg_color(pkb->cand_panel, ui_theme_soft_color(), LV_PART_ITEMS | LV_STATE_PRESSED);
    }
}

lv_obj_t *ui_pinyin_kb_get_container(ui_pinyin_kb_t *pkb)
{
    return pkb ? pkb->wrap : NULL;
}
