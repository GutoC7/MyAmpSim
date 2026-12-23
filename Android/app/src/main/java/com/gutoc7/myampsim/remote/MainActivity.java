package com.gutoc7.myampsim.remote;

import android.annotation.SuppressLint;
import android.app.Activity;
import android.content.Context;
import android.content.SharedPreferences;
import android.content.res.Configuration;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.provider.Settings;
import android.view.View;
import android.view.WindowManager;
import android.view.inputmethod.InputMethodManager;
import android.webkit.RenderProcessGoneDetail;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.util.LinkedHashMap;
import java.util.Map;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Shows the computers that were found, and then the control page that My Amp Sim itself serves.
 * The page comes from the computer, so it always matches the version of the program.
 */
public final class MainActivity extends Activity {
    private static final String LAST_ADDRESS = "last_address";
    private static final Pattern ADDRESS = Pattern.compile("(\\d{1,3}(?:\\.\\d{1,3}){3})(?::(\\d{1,5}))?");

    private SharedPreferences settings;
    private FrameLayout root;
    private SearchView search;
    private TextView status;
    private String shownProblem; // Stays, also when computers are found. Null if there is none.
    private LinearLayout list;
    private View addressPanel;
    private boolean typesAddress; // Once opened, the panel stays
    private EditText addressBox;
    private final Map<String, String> computers = new LinkedHashMap<>(); // The names, by address

    private ComputerFinder finder;
    private WebView page; // Null while the list of computers is shown
    private String pageAddress = "";
    private boolean connectByItself = true; // Until you choose to go back to the list

    @Override
    protected void onCreate(Bundle savedState) {
        super.onCreate(savedState);
        settings = getSharedPreferences("settings", Context.MODE_PRIVATE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON); // Your hands are on the guitar
        root = new FrameLayout(this);
        setContentView(root);
        showComputers(null);
    }

    @Override
    protected void onStart() {
        super.onStart();
        if (page != null) page.onResume();
        else startFinder();
    }

    @Override
    protected void onStop() {
        stopFinder();
        if (page != null) page.onPause();
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        closePage();
        super.onDestroy();
    }

    @Override
    public void onBackPressed() {
        if (page == null) {
            super.onBackPressed();
            return;
        }
        // The page first closes whatever is open on it
        page.evaluateJavascript("window.goBack ? goBack() : false", closedSomething -> {
            if (!"true".equals(closedSomething)) leavePage(null);
        });
    }

    // --- THE LIST OF COMPUTERS ---

    private void showComputers(String problem) {
        shownProblem = problem;
        computers.clear();

        root.removeAllViews();
        getLayoutInflater().inflate(R.layout.computers, root);
        search = root.findViewById(R.id.search);
        status = root.findViewById(R.id.status);
        list = root.findViewById(R.id.computers);
        addressPanel = root.findViewById(R.id.address_panel);
        addressBox = root.findViewById(R.id.address);

        // Not stretched across a whole tablet
        View content = root.findViewById(R.id.content);
        content.getLayoutParams().width = Math.min(dp(460), contentWidth());

        addressBox.setText(pageAddress.isEmpty() ? settings.getString(LAST_ADDRESS, "") : pageAddress);
        addressBox.setOnEditorActionListener((view, action, event) -> {
            openTypedAddress();
            return true;
        });
        root.findViewById(R.id.connect).setOnClickListener(view -> openTypedAddress());
        root.findViewById(R.id.type_address).setOnClickListener(view -> {
            showAddressPanel();
            addressBox.requestFocus();
            getSystemService(InputMethodManager.class).showSoftInput(addressBox, 0);
        });
        if (typesAddress) showAddressPanel();
        showStatus();
    }

    private void showStatus() {
        boolean found = !computers.isEmpty();
        status.setText(shownProblem != null ? shownProblem : getString(found ? R.string.found : R.string.searching));
        status.setTextColor(getColor(shownProblem != null ? R.color.problem : R.color.accent));
        search.setSearching(!found);
        root.findViewById(R.id.steps).setVisibility(found || typesAddress ? View.GONE : View.VISIBLE);
    }

    /** In place of the steps, so that it fits above the keyboard. */
    private void showAddressPanel() {
        typesAddress = true;
        root.findViewById(R.id.steps).setVisibility(View.GONE);
        addressPanel.setVisibility(View.VISIBLE);
        root.findViewById(R.id.type_address).setVisibility(View.GONE);
    }

    /** The room for the list: the whole width, or the right half when the device is on its side. */
    private int contentWidth() {
        int width = dp(getResources().getConfiguration().screenWidthDp);
        boolean onItsSide = getResources().getConfiguration().orientation == Configuration.ORIENTATION_LANDSCAPE;
        return (onItsSide ? width / 2 : width) - dp(48);
    }

    @Override
    public void onConfigurationChanged(Configuration changed) {
        super.onConfigurationChanged(changed);
        if (page != null) return; // The page adapts by itself

        // Build the list again for the new shape, with everything that was on it
        Map<String, String> found = new LinkedHashMap<>(computers);
        String typed = addressBox.getText().toString();
        showComputers(shownProblem);
        addressBox.setText(typed);
        found.forEach(this::showComputer);
    }

    private void startFinder() {
        if (finder != null) return;
        finder = new ComputerFinder((address, name) -> runOnUiThread(() -> addComputer(address, name)));
        finder.start();
    }

    private void stopFinder() {
        if (finder != null) finder.finish();
        finder = null;
    }

    private void addComputer(String address, String name) {
        if (finder == null || page != null) return; // A late answer
        if (connectByItself && address.equals(settings.getString(LAST_ADDRESS, ""))) {
            openPage(address);
            return;
        }

        if (!computers.containsKey(address)) showComputer(address, name);
    }

    private void showComputer(String address, String name) {
        computers.put(address, name);
        View row = getLayoutInflater().inflate(R.layout.computer, list, false);
        row.<TextView>findViewById(R.id.name).setText(name);
        row.<TextView>findViewById(R.id.computer_address).setText(address);
        row.setOnClickListener(view -> openPage(address));
        list.addView(row);
        showStatus();
    }

    private void openTypedAddress() {
        String address = tidyAddress(addressBox.getText().toString());
        if (address == null) addressBox.setError(getString(R.string.bad_address));
        else openPage(address);
    }

    /** Adds the usual port if it is missing. Null if it is not an address at all. */
    static String tidyAddress(String typed) {
        Matcher match = ADDRESS.matcher(typed.trim().replaceFirst("^http://", "").replaceFirst("/$", ""));
        if (!match.matches()) return null;
        String port = match.group(2);
        return match.group(1) + ":" + (port != null ? port : String.valueOf(ComputerFinder.FIRST_PORT));
    }

    // --- THE CONTROL PAGE ---

    @SuppressLint("SetJavaScriptEnabled") // The page is an app of its own
    private void openPage(String address) {
        stopFinder();
        closePage();
        getSystemService(InputMethodManager.class).hideSoftInputFromWindow(root.getWindowToken(), 0);

        pageAddress = address;
        page = new WebView(this);
        page.setBackgroundColor(getColor(R.color.background));
        WebSettings web = page.getSettings();
        web.setJavaScriptEnabled(true);
        web.setDomStorageEnabled(true); // Remembers the pairing
        web.setAllowFileAccess(false);
        web.setAllowContentAccess(false);
        web.setTextZoom(100); // The page has its own sizes
        web.setUserAgentString(web.getUserAgentString() + " MyAmpSimRemote/1.1 (" + deviceName() + ")");
        page.setWebViewClient(new PageClient());

        root.removeAllViews();
        root.addView(page);
        page.loadUrl("http://" + address + "/");
    }

    private void leavePage(String problem) {
        connectByItself = false;
        closePage();
        showComputers(problem);
        startFinder();
    }

    private void closePage() {
        if (page == null) return;
        root.removeView(page);
        page.destroy();
        page = null;
    }

    private final class PageClient extends WebViewClient {
        @Override
        public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
            Uri url = request.getUrl();
            if ("myampsim".equals(url.getScheme())) { // The "another computer" button on the page
                view.post(() -> leavePage(null));
                return true;
            }
            return !pageAddress.equals(url.getAuthority()); // Nothing else opens in here
        }

        @Override
        public void onPageFinished(WebView view, String url) {
            boolean isOurPage = getString(R.string.app_name).equals(view.getTitle()); // And not an error page
            if (view == page && isOurPage) settings.edit().putString(LAST_ADDRESS, pageAddress).apply();
        }

        @Override
        public void onReceivedError(WebView view, WebResourceRequest request, WebResourceError error) {
            if (!request.isForMainFrame()) return;
            String problem = getString(R.string.no_answer, pageAddress);
            view.post(() -> {
                if (view == page) leavePage(problem);
            });
        }

        // Android runs the page in a process of its own, and may end it to free memory. Without this, the app would close too.
        @Override
        public boolean onRenderProcessGone(WebView view, RenderProcessGoneDetail detail) {
            if (view != page) return true;
            if (detail.didCrash()) leavePage(getString(R.string.page_stopped));
            else openPage(pageAddress);
            return true;
        }
    }

    // --- SMALL HELPERS ---

    /** The name you gave the device, for the list on the computer. */
    private String deviceName() {
        String name = Settings.Global.getString(getContentResolver(), "device_name");
        if (name == null || name.isEmpty()) name = Build.MODEL;
        name = name.replaceAll("[^\\x20-\\x7E]", "").trim(); // Browsers only send plain letters
        return name.isEmpty() ? "Android" : name;
    }

    private int dp(int size) {
        return Math.round(size * getResources().getDisplayMetrics().density);
    }
}
