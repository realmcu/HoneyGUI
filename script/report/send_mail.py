#
# Copyright (c) 2026, Realtek Semiconductor Corporation
#
# SPDX-License-Identifier: MIT
#

import os
import sys
import time

sys.path.append(r'D:\admin\DependTools\Python Lib\MailSending')
from mail import MailSending

def send_test_mail():
    test_result = os.getenv("Test_Result", "FAILURE")
    mail_content = "<html><p>build link: {}</p>".format(os.getenv("BUILD_URL", ""))
    if test_result != "SUCCESS":
        mail_content += "<p><strong style='color: red;'>test fail</strong></p>"
    else:
        mail_content += "<p>test pass</p>"
    mail_content += "</html>"
    send_mail = MailSending()
    send_mail.empty_sending_mail_info()
    send_mail.set_mail_subject('NightlyTest-HoneyGUI-bb2ultra {}'.format("fail" if test_result != "SUCCESS" else "pass"))
    send_mail.set_mail_from('bluetooth_jenkins <bluetooth_jenkins@realsil.com.cn>')
    send_mail.add_mail_to(['wn_bt_bt2_sd3@realsil.com.cn'])
    send_mail.add_mail_cc(['tracy_yan@realsil.com.cn'])
    send_mail.set_mail_content(mail_content, True)
    send_mail.send_mail()
    time.sleep(5)
    send_mail.quit()

if __name__ == '__main__':
    send_test_mail()
