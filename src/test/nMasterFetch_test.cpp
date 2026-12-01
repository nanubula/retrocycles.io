#include "doctest.h"

#include "nMasterFetch.h"

// The desktop client's master list plan (nMasterFetch.h): which master is asked, the next one after a lookup or a login that
// fails or waits too long, the end after a refusal, and the list's wait. No network: the steps are told what happened.

TEST_CASE( "nMasterFetchPlan: no masters ends at once" )
{
    nMasterFetchPlan plan;
    plan.Start( 0, 100 );
    CHECK( plan.Done() );
    CHECK( plan.GetResult() == nMasterFetchPlan::Result_NoAnswer );
}

TEST_CASE( "nMasterFetchPlan: the first master answers" )
{
    nMasterFetchPlan plan;
    plan.Start( 4, 100 );
    CHECK( plan.GetStep() == nMasterFetchPlan::Step_Resolve );
    CHECK( plan.Master() == 0 );
    CHECK( plan.GetResult() == nMasterFetchPlan::Result_Busy );
    plan.Resolved( true, 100.2 );
    CHECK( plan.GetStep() == nMasterFetchPlan::Step_Login );
    plan.LoggedIn( nMasterFetchPlan::Login_Accepted, 100.5 );
    CHECK( plan.GetStep() == nMasterFetchPlan::Step_Sync );
    plan.Synced( 101 );
    CHECK( plan.GetStep() == nMasterFetchPlan::Step_List );
    CHECK_FALSE( plan.Late( 150 ) );
    plan.Listed();
    CHECK( plan.Done() );
    CHECK( plan.GetResult() == nMasterFetchPlan::Result_Listed );
}

TEST_CASE( "nMasterFetchPlan: masters that do not answer, one after the other, then none" )
{
    nMasterFetchPlan plan;
    plan.Start( 3, 0 );
    // no address
    plan.Resolved( false, 1 );
    CHECK( plan.Master() == 1 );
    CHECK( plan.GetStep() == nMasterFetchPlan::Step_Resolve );
    // no login answer
    plan.Resolved( true, 1.1 );
    plan.LoggedIn( nMasterFetchPlan::Login_NoAnswer, 6.1 );
    CHECK( plan.Master() == 2 );
    CHECK( plan.GetStep() == nMasterFetchPlan::Step_Resolve );
    // a lookup that takes too long
    CHECK_FALSE( plan.Late( 6.1 + plan.resolveWait - .01 ) );
    CHECK( plan.Late( 6.1 + plan.resolveWait ) );
    plan.GiveUp( 6.1 + plan.resolveWait );
    CHECK( plan.Done() );
    CHECK( plan.GetResult() == nMasterFetchPlan::Result_NoAnswer );
    // the lookup's late answer changes nothing
    plan.Resolved( true, 20 );
    CHECK( plan.Done() );
    CHECK( plan.GetResult() == nMasterFetchPlan::Result_NoAnswer );
}

TEST_CASE( "nMasterFetchPlan: a late login goes on to the next master" )
{
    nMasterFetchPlan plan;
    plan.Start( 2, 0 );
    plan.Resolved( true, 0 );
    CHECK_FALSE( plan.Late( plan.loginWait - .01 ) );
    CHECK( plan.Late( plan.loginWait ) );
    plan.GiveUp( plan.loginWait );
    CHECK( plan.Master() == 1 );
    CHECK( plan.GetStep() == nMasterFetchPlan::Step_Resolve );
    CHECK_FALSE( plan.Late( plan.loginWait + .1 ) );
}

TEST_CASE( "nMasterFetchPlan: a refusal ends it, the other masters are not asked" )
{
    nMasterFetchPlan plan;
    plan.Start( 4, 0 );
    plan.Resolved( true, 0 );
    plan.LoggedIn( nMasterFetchPlan::Login_Refused, 1 );
    CHECK( plan.Done() );
    CHECK( plan.GetResult() == nMasterFetchPlan::Result_Denied );
    CHECK( plan.Master() == 0 );
}

TEST_CASE( "nMasterFetchPlan: late syncs go on to the list, a late list keeps what came" )
{
    nMasterFetchPlan plan;
    plan.Start( 1, 0 );
    plan.Resolved( true, 0 );
    plan.LoggedIn( nMasterFetchPlan::Login_Accepted, 1 );
    CHECK( plan.Late( 1 + plan.syncWait ) );
    plan.GiveUp( 1 + plan.syncWait );
    CHECK( plan.GetStep() == nMasterFetchPlan::Step_List );
    double const listFrom = 1 + plan.syncWait;
    CHECK_FALSE( plan.Late( listFrom + plan.listWait - .01 ) );
    CHECK( plan.Late( listFrom + plan.listWait ) );
    plan.GiveUp( listFrom + plan.listWait );
    CHECK( plan.Done() );
    CHECK( plan.GetResult() == nMasterFetchPlan::Result_Listed );
    CHECK_FALSE( plan.Late( 1000 ) );
}

TEST_CASE( "nMasterFetchPlan: news for another step changes nothing" )
{
    nMasterFetchPlan plan;
    plan.Start( 2, 0 );
    plan.LoggedIn( nMasterFetchPlan::Login_Refused, 0 );
    plan.Synced( 0 );
    plan.Listed();
    CHECK( plan.GetStep() == nMasterFetchPlan::Step_Resolve );
    CHECK( plan.Master() == 0 );
    CHECK( plan.GetResult() == nMasterFetchPlan::Result_Busy );
}

TEST_CASE( "nMasterFetchPlan: the longest wait with no master that answers" )
{
    // four masters with no address in time and no login answer: never more than the plan's waits, and each a frame's work
    nMasterFetchPlan plan;
    plan.Start( 4, 0 );
    double now = 0;
    int steps = 0;
    while ( !plan.Done() && steps < 1000 )
    {
        now += .1;
        ++steps;
        if ( plan.Late( now ) )
            plan.GiveUp( now );
        else if ( plan.GetStep() == nMasterFetchPlan::Step_Resolve && now - static_cast< int >( now ) > .85 )
            plan.Resolved( true, now );
    }
    CHECK( plan.Done() );
    CHECK( plan.GetResult() == nMasterFetchPlan::Result_NoAnswer );
    CHECK( now <= 4 * ( plan.resolveWait + plan.loginWait ) + .5 );
}
