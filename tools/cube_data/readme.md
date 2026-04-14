# API:
## 0. /api/health 
    只要返回200即表示服务可用
## 1. /api/cubedata/nodegraph
    1. /api/cubedata/nodegraph?job_name=xxx&type=xxx&op=xx
        job_name: same as metrics job_name. 表示一个完整的部署环境，无此参数则默认为空值
        op: addnodes, delnodes, addedges, deledges
        type: 0, 1, 2, 3
## 2. /api/nodegraph
    1. /api/nodegraph/fields
    2. /api/nodegraph/data?type=xxx&job_name=xxx
        type: 0, 1, 2, 3
        job_name: grafana配置和传入. 如果无此参数则默认为空
