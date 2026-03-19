DROP TABLE IF EXISTS `myhome_plants`;
CREATE TABLE `myhome_plants` (
  `account_id` INT UNSIGNED NOT NULL,
  `field_num` TINYINT UNSIGNED NOT NULL COMMENT '1-4号田地',
  `grow_state` TINYINT UNSIGNED NOT NULL COMMENT '1=种下 2=生长 3=成熟 4=枯萎',
  `plant_time` INT UNSIGNED NOT NULL,
  `mature_time` INT UNSIGNED NOT NULL DEFAULT 0,
  `fertilized` TINYINT UNSIGNED NOT NULL DEFAULT 0,
  PRIMARY KEY (`account_id`,`field_num`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;