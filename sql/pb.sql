CREATE TABLE `PbToYyEventConfig` (
    `yy_event_id`  int unsigned  NOT NULL PRIMARY KEY COMMENT "yy事件id",
    `project_id`   int unsigned  NOT NULL DEFAULT 0   COMMENT "PB事件的项目ID",
    `pb_event_id`  int unsigned  NOT NULL DEFAULT 0   COMMENT "PB事件的ID",
    `status`       tinyint       NOT NULL DEFAULT 0   COMMENT "状态",

    `created` TIMESTAMP DEFAULT CURRENT_TIMESTAMP                             COMMENT '自动创建的日期时间',
    `updated` TIMESTAMP DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP COMMENT '自动更新的日期时间',

    INDEX idx_project_id(`project_id`),
    INDEX idx_pb_event_id(`pb_event_id`),
    UNIQUE KEY `unique_pb` (`project_id`, `pb_event_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE utf8mb4_unicode_ci;
