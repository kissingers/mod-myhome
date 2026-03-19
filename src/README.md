# AzerothCore mod-myhome

[![Build Status](https://github.com/kissingers/mod-myhome)

## 描述
这是一个为AzerothCore打造的现代化玩家家园模块，包含以下核心功能：
- 家园独立位面：每个玩家拥有专属家园位面，离开后自动恢复公共位面
- 种菜系统：玩家可在自家菜地种植种子，成熟后收获奖励
- 小鸡宠物系统：家园内可交互的小鸡NPC，支持喂食、跟随等功能

## 依赖
- AzerothCore >= commit 77f1363
- 数据库：MySQL 8.0+

## 安装
1. 将模块放入AzerothCore的`modules/mod-myhome`目录
2. 导入数据库脚本：`data/sql/mod_myhome.sql`
3. 复制配置文件：`cp conf/mod_myhome.conf.dist <服务器配置目录>/mod_myhome.conf`
4. 重新编译AzerothCore：`cmake --build . --target mod-myhome`
5. 启动世界服务器

## 游戏内使用
### 家园基础
- 进入家园地图（默认Zone ID: 876）自动进入专属位面
- 离开家园地图自动恢复公共位面

### 种菜系统
1. 获得种子物品（ID: 45000）
2. 在家园菜地区域使用种子，种下作物
3. 1小时后点击菜地GameObject收获奖励（金币+材料）

### 小鸡宠物
1. 在家园找到小鸡NPC（ID: 500040）
2. 交互选项：
   - 喂食：消耗小麦面包（ID: 4604）提升亲密度
   - 跟随：召唤小鸡宠物跟随玩家

## 配置
修改`mod_myhome.conf`文件可自定义：
- 家园地图ID、相位基础ID
- 种菜种子ID、生长时间、菜地范围
- 小鸡NPC/宠物模板ID、喂食物品ID

## 贡献
参考AzerothCore贡献规范，提交PR前请确保代码通过编译并测试。

## 致谢
- 全体mod提供现代化模块结构参考
- AzerothCore社区：核心框架支持