import groovy.json.JsonSlurper
import groovy.transform.Field

@Field def STRING_RELATIVE_PATH_TO_WORKSPACE = "relativepath_to_workspace"
@Field def STRING_RELATIVE_PATH_TO_WESTTOP = "relativepath_to_westtop"
@Field def STRING_ABS_PATH = "abspath"
@Field def STRING_REVISION = "revision" // can be branch name, revision or tag

@Field def SRC_HOME = "SRC"
@Field def HoneyRepo_Home = "${SRC_HOME}\\HoneyRepo"
@Field def Manifest_Project = "HoneyRepo/manifest"
@Field def MANIFEST_BRNACH = "west"
env["MANIFEST_PROJECT"] = Manifest_Project
env["MANIFEST_BRNACH"] = MANIFEST_BRNACH
@Field def STRING_WEST_HOME = "WestHome"

// manifest 里的 project 名
@Field def STRING_HONEYGUI = "honeygui"
@Field def STRING_HMI = "hmi"

@Field def BuildScript_Home = "${SRC_HOME}\\build"
@Field def BuildScript_Project = "HoneyRepo/build"
@Field def BuildScript_Branch = "v2"
env["BUILD_SCRIPT_PATH"] = BuildScript_Home

@Field def Temp_Dir = "temp"
@Field def chip_type = "rtl87x3g"
// nightly 跑哪个 yaml（相对 manifest 仓）
@Field def yaml_file_path = "bb2ultra\\rtl87x3g\\rtl8783gbf-evb-honeygui.yml"

@Field def jenkins_test_build_name = "jenkins-test-build.py"
@Field def jenkins_test_script_name = "jenkins-test.py"
@Field def retryCount = 3

// 与 script/jenkinsfile-ci.groovy 保持一致：branch -> 执行机标签前缀 / 节流
@Field def HONEYGUI_BRANCH_CUT_MAP = [
    "main": [
        "cutThrottle" : "BB2ULTRAACutTest",
        "slave_label_prefix":"bb2u-bcut",
        "branchMapping":""
    ],
    "master": [
        "cutThrottle" : "BB2ULTRAACutTest",
        "slave_label_prefix":"bb2u-bcut",
        "branchMapping":""
    ]
]

// nightly 要跑哪些模块：Test 置 1 才跑，改这里就能增减
@Field def test_module_map = [
    "HoneyGUI_CMD": [
        "label": "HoneyGUI",
        "Test": 0,
        "displayNmae": "HoneyGUI_CMD",
        "testResult": true
    ],
    "HoneyGUI_Simulator": [
        "label": "HoneyGUI",
        "Test": 0,
        "displayNmae": "HoneyGUI_Simulator",
        "testResult": true
    ],
    "HoneyGUI_Zephyr": [
        "label": "bb2u-bcut-honeygui-RTL8783GBF",
        "Test": 1,
        "displayNmae": "HoneyGUI_Zephyr",
        "testResult": true
    ]
]

// assigned in set_west_project_env(), read across functions
@Field def West_Home = ""
@Field def HONEYGUI_BRANCH_NAME = null
@Field def HONEYGUI_ABSPATH = null
@Field def HONEYGUI_RELAVE_PATH_TO_WORKSPACE = null
@Field def HMI_RELAVE_PATH_TO_WORKSPACE = null

@Field def nightly_trigger_type = ""
@Field def build_date = null
@Field def build_datePart = null

build_date = new Date(currentBuild.startTimeInMillis)
build_datePart = build_date.format("yyyy/MM/dd")
env['build_datePart'] = build_datePart


def emptyFolder(folderName){
    if (fileExists("${folderName}")){
        dir("${folderName}"){
            echo "clean dir ${folderName}"
            deleteDir()
        }
    }
}


def exe_cmd(cmd, return_res=false){
    if(isUnix()){
        if(return_res){
            return sh(returnStdout: true, encoding: 'utf-8', script: """#!/usr/bin/bash -l\n"""+cmd)
        }else{
            sh(encoding: 'utf-8', script: """#!/usr/bin/bash -l\n"""+cmd)
        }
    }else{
        if(return_res){
            return bat(label: '', returnStdout: true, encoding: 'utf-8', script: """@echo off \n"""+cmd)
        }else{
            bat(label: '', encoding: 'utf-8', script: cmd)
        }
    }
}


// 本 job 不进 SD，所以 protected 组永远不拉
def group_filter_decoration(t_group_filter=""){
    t_group_filter += ",-protected"
    if(t_group_filter.length() == 0){
        return ""
    }
    t_group_filter = t_group_filter.replaceFirst("^,","")
    t_group_filter = "-- ${t_group_filter}"
    return t_group_filter
}


def getBuildCause(temp_build){
    def build_causes = temp_build.getBuildCauses()
    def trigger_type = ""
    for(def i in build_causes){
        def description = i['shortDescription']
        if(description.indexOf("user") > 0){
            trigger_type = "USER"
            break
        }
        if(description.indexOf("timer") > 0){
            trigger_type = "TIMER"
            break
        }
        if(description.indexOf("SCM change") > 0){
            trigger_type = "SCM"
            break
        }
    }
    if(trigger_type.length() == 0){
        echo "unknown build cause, fallback to USER"
        trigger_type = "USER"
    }
    echo "Trigger type: ${trigger_type}"
    return trigger_type
}


def do_manifest_init(jenkinsCommonlibManagement, jenkinsGitManagement, jenkinsWestManagement, yaml_file_path){
    // return [git_log, manifest_path]
    jenkinsWestManagement.do_west_init("${HoneyRepo_Home}", "${GIT_URL}/${MANIFEST_PROJECT}", "${MANIFEST_BRNACH}", "default.yaml")

    def manifest_path = ""
    dir("${HoneyRepo_Home}"){
        jenkinsWestManagement.set_west_config("manifest", "group-filter", group_filter_decoration())
        manifest_path = jenkinsWestManagement.get_west_config("manifest", "path")
    }

    manifest_path = "${HoneyRepo_Home}\\${manifest_path}"
    echo "manifest_path -> ${manifest_path}"

    dir("${manifest_path}"){
        jenkinsGitManagement.do_git_clean()
    }
    jenkinsGitManagement.do_code_clone("${manifest_path}", "${GIT_URL}", "HoneyRepo/manifest", "west", "","west", true)

    dir("${HoneyRepo_Home}"){
        jenkinsWestManagement.set_west_config("manifest", "file", yaml_file_path)
    }

    return ["manifest_path": manifest_path]
}


def set_west_update_parameter(jenkinsWestManagement){
    jenkinsWestManagement.set_west_config("manifest", "group-filter", group_filter_decoration("-syspatch,-lowerpatch"))
}


def check_out_project(jenkinsWestManagement, jenkinsGitManagement, yaml_path, manifest_path){
    def yaml_json_file = "yaml_json_file.json"
    def top_yaml_json = ""
    def west_projects = [:]
    dir(BuildScript_Home){
        def python_script = "python ${WORKSPACE}\\${BuildScript_Home}\\utils\\west_helper.py -s convert_yaml_to_json"
        python_script += " -y ${WORKSPACE}\\${manifest_path}\\${yaml_path}"
        python_script += " -o ${WORKSPACE}\\${Temp_Dir}\\${yaml_json_file}"
        exe_cmd(python_script)
        def jsonSlurper = new JsonSlurper()
        top_yaml_json = readFile encoding: 'utf-8', file: "${WORKSPACE}\\${Temp_Dir}\\${yaml_json_file}"
        top_yaml_json = jsonSlurper.parseText(top_yaml_json)
        echo "${yaml_path} content -> \n ${top_yaml_json}"
    }

    dir("${HoneyRepo_Home}"){
        set_west_update_parameter(jenkinsWestManagement)
        jenkinsWestManagement.do_west_update() // first update exclude the isolate module
        //1.0 check gerrit project , branch in yaml
        //2.0 if yes, update project according to MAP, if rom, then checkout all the project
        //3.0 checkout the gerrit project, branch file as refspec
        west_projects = jenkinsWestManagement.get_west_projects()
        echo "west_projects: ${west_projects}"
    }

    return ["all_projects": west_projects]
}


def set_west_project_env(t_all_west_projects, manifest_path, yaml_name){
    env[STRING_WEST_HOME] = "${WORKSPACE}\\${HoneyRepo_Home}"
    West_Home = env[STRING_WEST_HOME]
    for(def t_p in t_all_west_projects.keySet()){
        def p = t_all_west_projects[t_p]
        env[p['name']] = p['name']
        env[p['name'] + "_relativepath_to_westtop"] = "${p['path']}"
        env[p['name'] + "_relativepath_to_workspace"] = "${HoneyRepo_Home}\\${p['path']}"
        env[p['name'] + "_abspath"] = "${WORKSPACE}\\${HoneyRepo_Home}\\${p['path']}"
        env[p['name'] + '_revision'] = p['revision']
    }
    HONEYGUI_BRANCH_NAME = env["${STRING_HONEYGUI}_${STRING_REVISION}"]
    HONEYGUI_ABSPATH = env["${STRING_HONEYGUI}_${STRING_ABS_PATH}"]
    HONEYGUI_RELAVE_PATH_TO_WORKSPACE = env["${STRING_HONEYGUI}_${STRING_RELATIVE_PATH_TO_WORKSPACE}"]
    HMI_RELAVE_PATH_TO_WORKSPACE = env["${STRING_HMI}_${STRING_RELATIVE_PATH_TO_WORKSPACE}"]

    echo "HONEYGUI_BRANCH_NAME ${HONEYGUI_BRANCH_NAME}"
    echo "HONEYGUI_ABSPATH ${HONEYGUI_ABSPATH}"
    echo "HONEYGUI_RELAVE_PATH_TO_WORKSPACE ${HONEYGUI_RELAVE_PATH_TO_WORKSPACE}"
    echo "HMI_RELAVE_PATH_TO_WORKSPACE ${HMI_RELAVE_PATH_TO_WORKSPACE}"

    env['yaml_abs_path'] = "${WORKSPACE}\\${manifest_path}\\${yaml_name}"
}


def write_commit_info_to_yaml(jenkinsWestManagement, yaml_file_path){
    def manifest_path = ""
    def temp_yaml_name = ""
    def temp_yaml_file = ""
    dir("${HoneyRepo_Home}"){
        manifest_path = jenkinsWestManagement.get_west_config("manifest", "path")
    }
    manifest_path = "${HoneyRepo_Home}/${manifest_path}"
    dir("${HoneyRepo_Home}"){
        temp_yaml_name = "${BUILD_NUMBER}.yml"
        temp_yaml_file = "${WORKSPACE}\\${Temp_Dir}\\${temp_yaml_name}"
        exe_cmd("""cp ${WORKSPACE}/${manifest_path}/${yaml_file_path} ${temp_yaml_file}""")
        def python_script = "python ${WORKSPACE}/${BuildScript_Home}/utils/west_helper.py -s update_project_revision"
        python_script += " -y ${temp_yaml_file}"
        exe_cmd(python_script)
        env["yaml_file"] = temp_yaml_file
    }
    dir(Temp_Dir){
        archiveArtifacts allowEmptyArchive: true, artifacts: "${temp_yaml_name}"
    }
}


// 与 jenkinsfile-ci.groovy 的 do_test_build 一致：jenkins-test-build.py 内部用 bat 编译，
// 再把测试脚本 / 烧录工具 / 报告脚本打成 stash 供执行机使用。
def do_test_build(){
    stage("Nightly TestBuild"){
        timeout(120){
            def script_dir = "${WORKSPACE}/${HONEYGUI_RELAVE_PATH_TO_WORKSPACE}/script"
            def build_cmd = "python ${script_dir}/${jenkins_test_build_name} Nightly --triggeredBy ${nightly_trigger_type}"
            for(def test_module in test_module_map.keySet()){
                if(test_module_map[test_module]["Test"] > 0){
                    build_cmd += " --${test_module}"
                }
            }
            try{
                emptyFolder('SRC/Dict')
                build_cmd += ' --binDir SRC/Dict'
                withEnv(["HONEYGUI_ROOT=${WORKSPACE}\\${HONEYGUI_RELAVE_PATH_TO_WORKSPACE}"]){
                    exe_cmd(build_cmd)
                }
            }catch(err){
                error err.message
            }

            withEnv(["HoneyRepo_ROOT=${WORKSPACE}\\${HoneyRepo_Home}", "HONEYGUI_ROOT=${WORKSPACE}\\${HONEYGUI_RELAVE_PATH_TO_WORKSPACE}"]){
                def copy_script_cmd = "python ${script_dir}/ftp/copy_script.py --testType Nightly --zipFolder script --localFolder test_script --workDir ${WORKSPACE}/SRC/Dict"
                exe_cmd(copy_script_cmd)
            }

            dir("${HONEYGUI_RELAVE_PATH_TO_WORKSPACE}/script"){
                stash includes: "ftp/download_test_files.py, ftp/ftp_helper.py, peripheral/, test/, base/", name: "Test-Script"
            }
            // 烧录工具：HMI 仓的 flash-win32-app.bat + mpcli
            dir("${HMI_RELAVE_PATH_TO_WORKSPACE}"){
                stash includes: "scripts/flash-win32-app.bat, scripts/tool/mpcli/mpcli.exe, scripts/tool/mpcli/config/**, scripts/tool/mpcli/fw/RTL87X3G/**, bin/",
                    name: "Download-Tool"
            }
            dir("${HONEYGUI_RELAVE_PATH_TO_WORKSPACE}/script"){
                stash includes: "base/parse_json.py, \
                                 ftp/ftp_helper.py, ftp/copy_script.py, \
                                 report/generate_test_report.py, \
                                 report/send_mail.py, \
                                 report/__init__.py, \
                                 ", name: "Dump-Files", allowEmpty: true
            }
        }
    }
}


def do_test(){
    if(!HONEYGUI_BRANCH_CUT_MAP.containsKey(HONEYGUI_BRANCH_NAME)){
        echo "Test for ${HONEYGUI_BRANCH_NAME} ${chip_type} is not supported, skip test"
        return
    }

    def builders = [:]
    for(def module in test_module_map.keySet()){
        def test_module = module
        if(test_module_map[test_module]["Test"] == 0){
            continue
        }
        def build_name = test_module_map[test_module]["displayNmae"]
        builders["${build_name}"] = {
            throttle([HONEYGUI_BRANCH_CUT_MAP[HONEYGUI_BRANCH_NAME]["cutThrottle"]]){
                try{
                    // 与 do_ci_test 一致：只有环境错误才重跑，业务失败直接判失败
                    def is_env_error = true
                    def test_result = false
                    retry(retryCount){
                        if(is_env_error == false){
                            error "Not env error, no need to retry"
                        }
                        def test_node = test_module_map[test_module]["label"]
                        node(test_node){
                            def test_cmd = ""
                            timestamps{
                                stage("${build_name}"){
                                    timeout(120){
                                        echo "execute ${build_name} test on node ${NODE_NAME}"
                                        emptyFolder("SRC")
                                        emptyFolder("script")
                                        emptyFolder("applications")
                                        emptyFolder("log")
                                        dir("script"){
                                            unstash "Test-Script"
                                        }
                                        dir("applications"){
                                            unstash "Download-Tool"
                                        }
                                        // 下载测试镜像
                                        try{
                                            exe_cmd("python script/ftp/download_test_files.py --module ${test_module}")
                                        }catch(download_err){
                                            is_env_error = false
                                            error "${download_err}"
                                        }
                                        // 跑测试：jenkins-test.py 内部调 bat 烧录 + 跑用例
                                        try{
                                            test_cmd = "python ${WORKSPACE}/script/${jenkins_test_script_name} Nightly 0"
                                            test_cmd += " --module ${test_module}"
                                            test_cmd += " --triggeredBy ${nightly_trigger_type}"
                                            test_cmd += " --triggeredDate ${build_datePart}"
                                            exe_cmd(test_cmd)
                                            echo "${test_module} test pass"
                                            test_result = true
                                        }catch(err){
                                            echo "${test_module} test fail ${err.message}"
                                            is_env_error = false
                                            test_module_map[test_module]["testResult"] = false
                                            error "execute ${test_module} test on ${NODE_NAME} failure"
                                        }finally{
                                            try{
                                                def dumplog_cmd = "python ${WORKSPACE}/script/${jenkins_test_script_name} Nightly 0 --module ${test_module} --step DUMPLOG"
                                                withEnv(["Test_Result=${test_result}"]){
                                                    exe_cmd(dumplog_cmd + " --dryrun")
                                                }
                                                stash includes: "SRC/report/jira_info~*.json", name: "Jira-Info-${test_module}", allowEmpty: true
                                            }catch(dump_err){
                                                echo "${dump_err}"
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }catch(err){
                    test_module_map[test_module]["testResult"] = false
                    error "run ${test_module} failed, ${err}"
                }
            }
        }
    }
    builders["failFast"] = false

    catchError{
        stage("Nightly Test"){
            parallel builders
        }
    }

    node("keilBuildServerPushJira"){
        emptyFolder("script")
        emptyFolder("SRC/report")
        dir("script"){
            unstash "Dump-Files"
        }
        stage("generate report"){
            for(def module in test_module_map.keySet()){
                if(test_module_map[module]["Test"] > 0){
                    try{
                        unstash "Jira-Info-${module}"
                    }catch(err){
                        echo "no jira info for ${module}: ${err.message}"
                    }
                }
            }
            catchError{
                try{
                    withEnv(["Test_Result=${currentBuild.currentResult}"]){
                        bat "python ${WORKSPACE}/script/report/generate_test_report.py"
                    }
                    archiveArtifacts allowEmptyArchive: true, artifacts: "SRC/report/index.html"
                    publishHTML([allowMissing: false, alwaysLinkToLastBuild: false, keepAll: false,
                                 reportDir: "SRC/report", reportFiles: 'index.html',
                                 reportName: 'Test Report', reportTitles: ''])
                }catch(err){
                    echo "${err}"
                }
            }
            try{
                exe_cmd("python ${WORKSPACE}/script/ftp/copy_script.py --step removeZip")
            }catch(err){
                echo "${err}"
            }
        }
        stage("send mail"){
            try{
                withEnv(["Test_Result=${currentBuild.currentResult}"]){
                    bat "python ${WORKSPACE}/script/report/send_mail.py"
                }
            }catch(err){
                echo "${err}"
            }
        }
    }
}


nightly_trigger_type = getBuildCause(currentBuild)

timestamps{
    catchError{
        throttle(["KeilBuild", "NightlyBuild"]){
            node("keilBuildServer"){
                emptyFolder(Temp_Dir)
                stage("Checkout code"){
                    checkout([$class: 'GitSCM',
                            branches: [[name: "refs/heads/${BuildScript_Branch}"]],
                            doGenerateSubmoduleConfigurations: false,
                            extensions: [[$class: 'SubmoduleOption', disableSubmodules: true, parentCredentials: true, recursiveSubmodules: true, reference: '', trackingSubmodules: false],[$class: 'RelativeTargetDirectory', relativeTargetDir: "${BuildScript_Home}"],[$class: 'CloneOption', noTags: false, reference: '', shallow: false, timeout: 50], [$class: 'CleanBeforeCheckout']],
                            submoduleCfg: [],
                            userRemoteConfigs: [[credentialsId: 'a47475ae-3cc6-4172-9baf-8b472d834b9f', name: 'origin', refspec: "+refs/heads/${BuildScript_Branch}:refs/remotes/origin/${BuildScript_Branch}", url: "${GIT_URL}/${BuildScript_Project}"]]])
                    def jenkinsCommonlibManagement = load "${WORKSPACE}\\${BuildScript_Home}\\jenkins\\jenkins-common-library.groovy"
                    def jenkinsGitManagement = load "${WORKSPACE}\\${BuildScript_Home}\\jenkins\\jenkins-git-management.groovy"
                    def jenkinsWestManagement = load "${WORKSPACE}\\${BuildScript_Home}\\jenkins\\jenkins-west-management.groovy"

                    echo "clean all the project dir "
                    def python_script = "python ${WORKSPACE}\\${BuildScript_Home}\\utils\\west_helper.py -s clean_git_dir_in_west -a"
                    python_script += " -w ${WORKSPACE}\\${HoneyRepo_Home}"
                    exe_cmd(python_script)

                    def manifest_init_res = do_manifest_init(jenkinsCommonlibManagement, jenkinsGitManagement, jenkinsWestManagement, yaml_file_path)
                    def manifest_path = manifest_init_res["manifest_path"]

                    def check_out_project_res = check_out_project(jenkinsWestManagement, jenkinsGitManagement, yaml_file_path, manifest_path)
                    set_west_project_env(check_out_project_res["all_projects"], manifest_path, yaml_file_path)
                    write_commit_info_to_yaml(jenkinsWestManagement, yaml_file_path)
                }
                withCredentials([[$class: 'UsernamePasswordMultiBinding', credentialsId: 'RS_FTP_ACCOUNT', usernameVariable: 'RS_USER', passwordVariable: 'RS_PWD'],
                                 [$class: 'UsernamePasswordMultiBinding', credentialsId: 'JIRA_ACCOUNT', usernameVariable: 'JIRA_USER', passwordVariable: 'JIRA_PWD'],
                                 [$class: 'UsernamePasswordMultiBinding', credentialsId: 'Sign_Server', usernameVariable: 'SIGN_SERVER_USER', passwordVariable: 'SIGN_SERVER_PWD']]){
                    do_test_build()
                }
            }
        }

        withCredentials([[$class: 'UsernamePasswordMultiBinding', credentialsId: 'RS_FTP_ACCOUNT', usernameVariable: 'RS_USER', passwordVariable: 'RS_PWD'],
                         [$class: 'UsernamePasswordMultiBinding', credentialsId: 'RT_FTP_ACCOUNT', usernameVariable: 'RT_USER', passwordVariable: 'RT_PWD'],
                         [$class: 'UsernamePasswordMultiBinding', credentialsId: 'JIRA_ACCOUNT', usernameVariable: 'JIRA_USER', passwordVariable: 'JIRA_PWD']]){
            do_test()
        }
    }
}
