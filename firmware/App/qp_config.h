/* Конфігурація QP/C 8.1.7 для проєкту Incident Recorder (ЛР5). */
#ifndef QP_CONFIG_H_
#define QP_CONFIG_H_

#define QP_API_VERSION       0
#define QF_MAX_ACTIVE        7U     /* 6 робочих AO + тестовий Hog; FreeRTOS-пріоритет = QP-пріоритет */
#define QF_MAX_EPOOL         1U     /* один пул динамічних подій */
#define QF_MAX_TICK_RATE     1U
#define QF_TIMEEVT_CTR_SIZE  4U
#define QF_EQUEUE_CTR_SIZE   1U
#define QF_MPOOL_CTR_SIZE    2U
#define QS_TIME_SIZE         4U
#define QS_CTR_SIZE          2U

#endif /* QP_CONFIG_H_ */
